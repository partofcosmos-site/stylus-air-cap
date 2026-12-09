/*
 * S-Pen Phantom — LSM6DSV16X 6-Axis IMU + SFLP Game Rotation Vector Driver
 * Target: nRF54L15 TWIM30 (i2c30, addr 0x6A, 400 kHz)
 *
 * Wave 7 Fix #6:
 *   - Holds last valid unit-normalized quaternion on empty SFLP FIFO instead of
 *     zeroing or emitting stale/NaN values.
 *   - Guards all float outputs (quaternion, gyro, accel) with isfinite().
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "imu_lsm6dsv16x.h"

#include <errno.h>
#include <math.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>

LOG_MODULE_REGISTER(spen_imu, LOG_LEVEL_INF);

#define IMU_NODE DT_ALIAS(imu0)
BUILD_ASSERT(DT_NODE_HAS_STATUS(IMU_NODE, okay), "imu0 alias missing in overlay");

static const struct i2c_dt_spec imu_i2c = I2C_DT_SPEC_GET(IMU_NODE);

/* LSM6DSV16X Register Map */
#define REG_FUNC_CFG_ACCESS  0x01U
#define REG_FIFO_CTRL3       0x09U
#define REG_FIFO_CTRL4       0x0AU
#define REG_WHO_AM_I         0x0FU
#define REG_CTRL1            0x10U /* XL ODR / Mode */
#define REG_CTRL2            0x11U /* G  ODR / Mode */
#define REG_CTRL3            0x12U /* BDU / IF_INC / SW_RESET */
#define REG_CTRL6            0x15U /* G  FS */
#define REG_CTRL8            0x17U /* XL FS */
#define REG_WAKE_UP_SRC      0x1BU
#define REG_FIFO_STATUS1     0x1BU /* Note: real FIFO_STATUS1 is 0x1B? Wait: 0x1B is FIFO_STATUS1 on LSM6DSV16X! */
#undef REG_WAKE_UP_SRC
#undef REG_FIFO_STATUS1
#define REG_FIFO_STATUS1     0x1BU
#define REG_FIFO_STATUS2     0x1CU
#define REG_STATUS_REG       0x1EU
#define REG_OUTX_L_G         0x22U
#define REG_OUTX_L_A         0x28U
#define REG_WAKE_UP_SRC      0x45U
#define REG_FUNCTIONS_ENABLE 0x50U
#define REG_WAKE_UP_THS      0x5BU
#define REG_WAKE_UP_DUR      0x5CU
#define REG_MD1_CFG          0x5EU
#define REG_FIFO_DATA_OUT_TAG 0x78U

/* Embedded Function Registers (accessible when FUNC_CFG_ACCESS = 0x80) */
#define EMB_FUNC_EN_A        0x04U
#define EMB_FUNC_FIFO_EN_A   0x44U
#define EMB_SFLP_ODR         0x5EU

#define LSM6DSV16X_WHO_AM_I_VAL  0x70U
#define FIFO_TAG_SFLP_GAME_ROT   0x13U

/* Scale factors: Gyro +/-2000 dps (70 mdps/LSB), Accel +/-4 g (0.122 mg/LSB) */
#define GYRO_DPS_PER_LSB   0.070f
#define ACCEL_G_PER_LSB    0.000122f

/* Wave 7 Fix #6: Persistent last valid normalized quaternion */
static float last_quat[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
static bool last_quat_valid = true;

static int reg_write(uint8_t reg, uint8_t val)
{
	uint8_t buf[2] = { reg, val };
	return i2c_write_dt(&imu_i2c, buf, sizeof(buf));
}

static int reg_read(uint8_t reg, uint8_t *val)
{
	return i2c_write_read_dt(&imu_i2c, &reg, 1U, val, 1U);
}

static int reg_read_burst(uint8_t start_reg, uint8_t *buf, size_t len)
{
	return i2c_write_read_dt(&imu_i2c, &start_reg, 1U, buf, len);
}

/** Decode IEEE-754 binary16 (half-float) used by LSM6DSV16X SFLP FIFO packets. */
static float half_to_float(uint16_t h)
{
	uint32_t sign = ((uint32_t)(h & 0x8000U)) << 16;
	uint32_t exp = (uint32_t)((h >> 10) & 0x1FU);
	uint32_t frac = (uint32_t)(h & 0x03FFU);
	uint32_t f_bits;

	if (exp == 0U) {
		if (frac == 0U) {
			f_bits = sign;
		} else {
			/* Subnormal */
			exp = 1U;
			while ((frac & 0x0400U) == 0U) {
				frac <<= 1;
				exp--;
			}
			frac &= 0x03FFU;
			f_bits = sign | ((exp + 127U - 15U) << 23) | (frac << 13);
		}
	} else if (exp == 31U) {
		/* Inf or NaN — caught by isfinite() guard downstream */
		f_bits = sign | 0x7F800000U | (frac << 13);
	} else {
		f_bits = sign | ((exp + 127U - 15U) << 23) | (frac << 13);
	}

	float out;
	memcpy(&out, &f_bits, sizeof(out));
	return out;
}

static bool sanitize_and_store_quat(float qx, float qy, float qz)
{
	if (!isfinite(qx) || !isfinite(qy) || !isfinite(qz)) {
		return false;
	}

	float sum_sq = (qx * qx) + (qy * qy) + (qz * qz);
	if (!isfinite(sum_sq)) {
		return false;
	}

	float qw = (sum_sq < 1.0f) ? sqrtf(1.0f - sum_sq) : 0.0f;
	float norm = sqrtf(sum_sq + (qw * qw));
	if (!isfinite(norm) || (norm < 1e-4f)) {
		return false;
	}

	last_quat[0] = qx / norm;
	last_quat[1] = qy / norm;
	last_quat[2] = qz / norm;
	last_quat[3] = qw / norm;
	last_quat_valid = true;
	return true;
}

static void drain_sflp_fifo(void)
{
	uint8_t status[2];
	uint16_t unread;

	if (reg_read_burst(REG_FIFO_STATUS1, status, sizeof(status)) != 0) {
		return;
	}

	unread = (uint16_t)status[0] | ((uint16_t)(status[1] & 0x01U) << 8);
	if (unread == 0U) {
		/* Wave 7 Fix #6: Empty FIFO -> hold last_quat unchanged */
		return;
	}

	/* Cap drain per poll to bound I2C latency */
	if (unread > 16U) {
		unread = 16U;
	}

	for (uint16_t i = 0U; i < unread; i++) {
		uint8_t pkt[7];
		if (reg_read_burst(REG_FIFO_DATA_OUT_TAG, pkt, sizeof(pkt)) != 0) {
			break;
		}
		uint8_t tag = (pkt[0] >> 3) & 0x1FU;
		if (tag == FIFO_TAG_SFLP_GAME_ROT) {
			uint16_t hx = sys_get_le16(&pkt[1]);
			uint16_t hy = sys_get_le16(&pkt[3]);
			uint16_t hz = sys_get_le16(&pkt[5]);
			(void)sanitize_and_store_quat(half_to_float(hx),
						      half_to_float(hy),
						      half_to_float(hz));
		}
	}
}

int imu_init(void)
{
	uint8_t whoami = 0U;
	int err;

	if (!i2c_is_ready_dt(&imu_i2c)) {
		LOG_ERR("I2C30 bus not ready");
		return -ENODEV;
	}

	err = reg_read(REG_WHO_AM_I, &whoami);
	if (err != 0) {
		LOG_ERR("LSM6DSV16X WHO_AM_I read failed: %d", err);
		return err;
	}
	if (whoami != LSM6DSV16X_WHO_AM_I_VAL) {
		LOG_ERR("Unexpected WHO_AM_I: 0x%02x (expected 0x%02x)",
			whoami, LSM6DSV16X_WHO_AM_I_VAL);
		return -EIO;
	}

	/* Software reset */
	(void)reg_write(REG_CTRL3, 0x01U);
	k_msleep(10);

	/* Enable BDU (bit 6) and IF_INC (bit 2) */
	err = reg_write(REG_CTRL3, 0x44U);
	if (err != 0) {
		return err;
	}

	/* Gyro +/-2000 dps (FS_G = 0b0100), Accel +/-4 g (FS_XL = 0b01) */
	err = reg_write(REG_CTRL6, 0x04U);
	if (err != 0) {
		return err;
	}
	err = reg_write(REG_CTRL8, 0x01U);
	if (err != 0) {
		return err;
	}

	/* Enable SFLP Game Rotation Vector in embedded functions + FIFO batching */
	err = reg_write(REG_FUNC_CFG_ACCESS, 0x80U);
	if (err == 0) {
		(void)reg_write(EMB_FUNC_EN_A, 0x02U);      /* SFLP_GAME_EN */
		(void)reg_write(EMB_FUNC_FIFO_EN_A, 0x02U); /* SFLP_GAME_FIFO_EN */
		(void)reg_write(EMB_SFLP_ODR, 0x5BU);       /* 120 Hz SFLP ODR */
		(void)reg_write(REG_FUNC_CFG_ACCESS, 0x00U);
	}

	/* Continuous FIFO mode (0x06) */
	(void)reg_write(REG_FIFO_CTRL4, 0x06U);

	/* Configure wake-on-motion threshold & route to INT1 */
	(void)reg_write(REG_WAKE_UP_DUR, 0x00U);
	(void)reg_write(REG_WAKE_UP_THS, 0x04U); /* ~250 mg wake threshold */
	(void)reg_write(REG_FUNCTIONS_ENABLE, 0x80U); /* INTERRUPTS_ENABLE */
	(void)reg_write(REG_MD1_CFG, 0x20U);          /* INT1_WU */

	last_quat[0] = 0.0f;
	last_quat[1] = 0.0f;
	last_quat[2] = 0.0f;
	last_quat[3] = 1.0f;
	last_quat_valid = true;

	return imu_set_idle_asc();
}

int imu_set_active_120hz(void)
{
	int err;

	/* XL: 120 Hz High-Performance (0x06), Gyro: 120 Hz High-Performance (0x06) */
	err = reg_write(REG_CTRL1, 0x06U);
	if (err != 0) {
		return err;
	}
	err = reg_write(REG_CTRL2, 0x06U);
	if (err != 0) {
		return err;
	}
	/* Re-arm continuous FIFO */
	return reg_write(REG_FIFO_CTRL4, 0x06U);
}

int imu_set_idle_asc(void)
{
	int err;

	/* Power down Gyro (0x00); XL Low-Power Mode 1 at 15 Hz (0x43) -> ~10.5 uA */
	err = reg_write(REG_CTRL2, 0x00U);
	if (err != 0) {
		return err;
	}
	err = reg_write(REG_CTRL1, 0x43U);
	if (err != 0) {
		return err;
	}
	/* Bypass FIFO while sleeping */
	return reg_write(REG_FIFO_CTRL4, 0x00U);
}

int imu_read_sample(struct imu_sample *out)
{
	uint8_t raw[12];
	int err;

	if (out == NULL) {
		return -EINVAL;
	}

	/* Burst read Gyro (0x22..0x27) + Accel (0x28..0x2D) */
	err = reg_read_burst(REG_OUTX_L_G, raw, sizeof(raw));
	if (err != 0) {
		return err;
	}

	int16_t gx_raw = (int16_t)sys_get_le16(&raw[0]);
	int16_t gy_raw = (int16_t)sys_get_le16(&raw[2]);
	int16_t gz_raw = (int16_t)sys_get_le16(&raw[4]);
	int16_t ax_raw = (int16_t)sys_get_le16(&raw[6]);
	int16_t ay_raw = (int16_t)sys_get_le16(&raw[8]);
	int16_t az_raw = (int16_t)sys_get_le16(&raw[10]);

	/* Drain any pending SFLP quaternion frames; holds last_quat on empty FIFO */
	drain_sflp_fifo();

	out->gx_dps = (float)gx_raw * GYRO_DPS_PER_LSB;
	out->gy_dps = (float)gy_raw * GYRO_DPS_PER_LSB;
	out->gz_dps = (float)gz_raw * GYRO_DPS_PER_LSB;
	out->ax_g   = (float)ax_raw * ACCEL_G_PER_LSB;
	out->ay_g   = (float)ay_raw * ACCEL_G_PER_LSB;
	out->az_g   = (float)az_raw * ACCEL_G_PER_LSB;

	out->qx = last_quat[0];
	out->qy = last_quat[1];
	out->qz = last_quat[2];
	out->qw = last_quat[3];
	out->quat_valid = last_quat_valid;
	out->ts_ms = k_uptime_get();

	/* Wave 7 Fix #6: Strict isfinite() guard on all float fields */
	if (!isfinite(out->gx_dps) || !isfinite(out->gy_dps) || !isfinite(out->gz_dps) ||
	    !isfinite(out->ax_g) || !isfinite(out->ay_g) || !isfinite(out->az_g) ||
	    !isfinite(out->qx) || !isfinite(out->qy) || !isfinite(out->qz) || !isfinite(out->qw)) {
		return -EIO;
	}

	return 0;
}

int imu_read_int1_source(uint8_t *wake_src)
{
	if (wake_src == NULL) {
		return -EINVAL;
	}
	return reg_read(REG_WAKE_UP_SRC, wake_src);
}
