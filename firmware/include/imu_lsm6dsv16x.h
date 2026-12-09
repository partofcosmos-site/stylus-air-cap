/*
 * S-Pen Phantom — LSM6DSV16X 6-Axis IMU + SFLP Quaternion Driver
 * Pure data structures are host-testable; I2C hardware calls compile under Zephyr.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SPEN_PHANTOM_IMU_LSM6DSV16X_H_
#define SPEN_PHANTOM_IMU_LSM6DSV16X_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Unified 6-DOF + SFLP game rotation vector sample. */
struct imu_sample {
	float qx;        /* Normalized SFLP quaternion X (-1..1) */
	float qy;        /* Normalized SFLP quaternion Y (-1..1) */
	float qz;        /* Normalized SFLP quaternion Z (-1..1) */
	float qw;        /* Normalized SFLP quaternion W (-1..1) */
	float gx_dps;    /* Angular rate X in deg/s */
	float gy_dps;    /* Angular rate Y in deg/s */
	float gz_dps;    /* Angular rate Z in deg/s */
	float ax_g;      /* Linear acceleration X in g */
	float ay_g;      /* Linear acceleration Y in g */
	float az_g;      /* Linear acceleration Z in g */
	int64_t ts_ms;   /* Monotonic timestamp in ms */
	bool quat_valid; /* True if quaternion is finite and unit-normalized */
};

/** Initialize LSM6DSV16X over I2C30 (0x6A), verify WHO_AM_I=0x70, enter 10.5 uA ASC idle. */
int imu_init(void);

/** Switch LSM6DSV16X into 120 Hz High-Performance + SFLP Game Rotation Vector mode. */
int imu_set_active_120hz(void);

/** Return LSM6DSV16X to 10.5 uA Adaptive Self-Configuration (ASC) wake-on-motion idle. */
int imu_set_idle_asc(void);

/**
 * Read latest 6-DOF + SFLP quaternion sample.
 * Wave 7 Fix #6: On empty SFLP FIFO, holds last valid normalized quaternion instead
 * of zeroing or returning stale NaN; guards every component with isfinite().
 */
int imu_read_sample(struct imu_sample *out);

/** Read and latch-clear WAKE_UP_SRC (0x1B) after IMU_INT1 rising edge. */
int imu_read_int1_source(uint8_t *wake_src);

#ifdef __cplusplus
}
#endif

#endif /* SPEN_PHANTOM_IMU_LSM6DSV16X_H_ */
