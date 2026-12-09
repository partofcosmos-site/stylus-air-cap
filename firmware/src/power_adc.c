/*
 * S-Pen Phantom — Switched-Divider Battery SAADC & System-OFF Power Manager
 * Target: nRF54L15 (AIN0 = P1.04, ADC_EN = P0.04, wake pins P0.02 & P0.03 only)
 *
 * Wave 7 Fixes Baked In:
 *   - 300 us settle delay for 1 nF C0G cap across 1M/1M switched divider.
 *   - Unified rounded 64-bit fixed-point mV conversion + single monotonic LiPo SOC LUT.
 *   - System-OFF wakeup strictly restricted to P0.02 (IMU_INT1) & P0.03 (BTN_AIR_ACT_N)
 *     inside irq_lock() to prevent GPIOTE sense inversion (never touches P2).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "power_adc.h"

#include <errno.h>
#include <stddef.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/irq.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/poweroff.h>

LOG_MODULE_REGISTER(spen_power, LOG_LEVEL_INF);

#define ZEPHYR_USER_NODE DT_PATH(zephyr_user)
#define ADC_EN_NODE      DT_ALIAS(adc_en)
#define AIR_BTN_NODE     DT_ALIAS(air_btn)
#define IMU_INT1_NODE    DT_ALIAS(imu_int1)

BUILD_ASSERT(DT_NODE_HAS_PROP(ZEPHYR_USER_NODE, io_channels), "io-channels missing");
BUILD_ASSERT(DT_NODE_HAS_STATUS(ADC_EN_NODE, okay), "adc-en alias missing");

static const struct adc_dt_spec batt_adc = ADC_DT_SPEC_GET_BY_IDX(ZEPHYR_USER_NODE, 0);
static const struct gpio_dt_spec adc_en  = GPIO_DT_SPEC_GET(ADC_EN_NODE, gpios);
static const struct gpio_dt_spec btn_pin = GPIO_DT_SPEC_GET(AIR_BTN_NODE, gpios);
static const struct gpio_dt_spec imu_pin = GPIO_DT_SPEC_GET(IMU_INT1_NODE, gpios);

#define ADC_DIVIDER_SETTLE_US  300U  /* Wave 7 fix: 1 nF C0G settle time */
#define ADC_SAMPLE_COUNT       4U
#define ADC_RESOLUTION_BITS    12U
#define ADC_DIVIDER_RATIO_NUM  2LL   /* 1M / 1M voltage divider -> VBAT = 2 * V_AIN0 */
#define ADC_DIVIDER_RATIO_DEN  1LL

/* Unified 11-point 12 mAh LiPo OCV -> SOC (%) LUT (strictly monotonic) */
struct lipo_lut_pt {
	uint16_t mv;
	uint8_t soc;
};

static const struct lipo_lut_pt k_lipo_soc_lut[] = {
	{ 3350U,   0U },
	{ 3500U,   5U },
	{ 3600U,  12U },
	{ 3680U,  22U },
	{ 3740U,  35U },
	{ 3790U,  50U },
	{ 3850U,  65U },
	{ 3920U,  78U },
	{ 4000U,  88U },
	{ 4100U,  95U },
	{ 4200U, 100U },
};

uint8_t power_adc_mv_to_soc(uint16_t voltage_mv)
{
	const size_t n = ARRAY_SIZE(k_lipo_soc_lut);

	if (voltage_mv <= k_lipo_soc_lut[0].mv) {
		return 0U;
	}
	if (voltage_mv >= k_lipo_soc_lut[n - 1U].mv) {
		return 100U;
	}

	for (size_t i = 0U; i + 1U < n; i++) {
		if (voltage_mv <= k_lipo_soc_lut[i + 1U].mv) {
			int64_t dv = (int64_t)voltage_mv - (int64_t)k_lipo_soc_lut[i].mv;
			int64_t span_v = (int64_t)k_lipo_soc_lut[i + 1U].mv -
					 (int64_t)k_lipo_soc_lut[i].mv;
			int64_t span_s = (int64_t)k_lipo_soc_lut[i + 1U].soc -
					 (int64_t)k_lipo_soc_lut[i].soc;
			int64_t interp = (int64_t)k_lipo_soc_lut[i].soc +
					 ((dv * span_s) + (span_v / 2LL)) / span_v;
			return (uint8_t)interp;
		}
	}

	return 100U;
}

int power_adc_init(void)
{
	int err;

	if (!adc_is_ready_dt(&batt_adc)) {
		LOG_ERR("SAADC device not ready");
		return -ENODEV;
	}
	if (!gpio_is_ready_dt(&adc_en)) {
		LOG_ERR("ADC_EN GPIO not ready");
		return -ENODEV;
	}

	/* Keep switched divider OFF at boot (0 uA leakage) */
	err = gpio_pin_configure_dt(&adc_en, GPIO_OUTPUT_INACTIVE);
	if (err != 0) {
		return err;
	}

	err = adc_channel_setup_dt(&batt_adc);
	if (err != 0) {
		LOG_ERR("SAADC channel setup failed: %d", err);
		return err;
	}

	return 0;
}

int power_adc_sample(struct power_battery_status *out)
{
	int16_t sample_buf = 0;
	struct adc_sequence seq = {
		.buffer = &sample_buf,
		.buffer_size = sizeof(sample_buf),
	};
	int64_t raw_sum = 0;
	int err;

	if (out == NULL) {
		return -EINVAL;
	}

	err = adc_sequence_init_dt(&batt_adc, &seq);
	if (err != 0) {
		return err;
	}

	/* Energize 1M/1M divider and wait 300 us for 1 nF C0G cap to settle */
	(void)gpio_pin_set_dt(&adc_en, 1);
	k_busy_wait(ADC_DIVIDER_SETTLE_US);

	for (uint32_t i = 0U; i < ADC_SAMPLE_COUNT; i++) {
		err = adc_read_dt(&batt_adc, &seq);
		if (err != 0) {
			(void)gpio_pin_set_dt(&adc_en, 0);
			return err;
		}
		if (sample_buf < 0) {
			sample_buf = 0;
		}
		raw_sum += (int64_t)sample_buf;
	}

	/* Immediately disable divider to eliminate static current draw */
	(void)gpio_pin_set_dt(&adc_en, 0);

	/* Unified rounded 64-bit mV conversion:
	 * nRF54L15 internal ref = 900 mV (or DT vref_mv), gain = 1/2 -> FS = 2 * vref_mv */
	int64_t raw_avg = (raw_sum + (int64_t)(ADC_SAMPLE_COUNT / 2U)) / (int64_t)ADC_SAMPLE_COUNT;
	int32_t pin_mv = (int32_t)raw_avg;

	err = adc_raw_to_millivolts_dt(&batt_adc, &pin_mv);
	if (err != 0) {
		/* Deterministic fallback using 900 mV internal ref & 1/2 gain */
		int64_t fs_mv = 1800LL;
		int64_t denom = (1LL << ADC_RESOLUTION_BITS);
		pin_mv = (int32_t)(((raw_avg * fs_mv) + (denom / 2LL)) / denom);
	}

	int64_t vbat_mv = ((int64_t)pin_mv * ADC_DIVIDER_RATIO_NUM +
			   (ADC_DIVIDER_RATIO_DEN / 2LL)) / ADC_DIVIDER_RATIO_DEN;
	if (vbat_mv < 0LL) {
		vbat_mv = 0LL;
	} else if (vbat_mv > 5000LL) {
		vbat_mv = 5000LL;
	}

	out->voltage_mv = (uint16_t)vbat_mv;
	out->soc_pct = power_adc_mv_to_soc(out->voltage_mv);
	out->charging = false;

	return 0;
}

void power_enter_system_off(bool wake_on_imu, bool wake_on_btn)
{
	/* Wave 7 fix: Wrap SENSE configuration + sys_poweroff() in irq_lock()
	 * and restrict wake pins strictly to P0.02 (IMU_INT1) & P0.03 (BTN_AIR_ACT_N). */
	unsigned int key = irq_lock();

	(void)gpio_pin_set_dt(&adc_en, 0);

	(void)gpio_pin_interrupt_configure_dt(
		&imu_pin, wake_on_imu ? GPIO_INT_LEVEL_ACTIVE : GPIO_INT_DISABLE);
	(void)gpio_pin_interrupt_configure_dt(
		&btn_pin, wake_on_btn ? GPIO_INT_LEVEL_ACTIVE : GPIO_INT_DISABLE);

	sys_poweroff();
	irq_unlock(key);
}
