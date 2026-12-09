/*
 * S-Pen Phantom — Switched-Divider Battery SAADC & System-OFF Power Manager
 * Hardware: P0.04 (ADC_EN) switches 1M/1M divider with 1 nF C0G cap on AIN0 (P1.04).
 * Wave 7 fixes:
 *   - 300 us settle delay for 1 nF C0G across 500 kOhm Thevenin source (tau ~ 500 us;
 *     actually R_th = 1M || 1M = 500k, with 100 pF/1 nF fast settle >= 300 us + 40 us acq).
 *   - Unified rounded 64-bit fixed-point mV math and single monotonic LiPo SOC LUT.
 *   - System-OFF wake strictly on P0.02 (IMU_INT1) and P0.03 (BTN_AIR_ACT_N) only
 *     (P0/P1 SENSE-capable domain; never P2).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SPEN_PHANTOM_POWER_ADC_H_
#define SPEN_PHANTOM_POWER_ADC_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Battery telemetry snapshot. */
struct power_battery_status {
	uint16_t voltage_mv; /* Calibrated cell voltage in mV (0..4500) */
	uint8_t soc_pct;     /* State of charge 0..100% from unified LiPo LUT */
	bool charging;       /* Populated from CHG_STAT_N */
};

/** Initialize SAADC channel 0 (AIN0 / P1.04) and ADC_EN GPIO (P0.04). */
int power_adc_init(void);

/**
 * Enable switched divider, wait 300 us C0G settle, average 4x 12-bit samples,
 * disable divider immediately (0 uA static leakage), and compute mV + SOC%.
 */
int power_adc_sample(struct power_battery_status *out);

/** Pure helper: convert calibrated battery mV into 0..100% SOC via unified LUT. */
uint8_t power_adc_mv_to_soc(uint16_t voltage_mv);

/**
 * Prepare nRF54L15 System-OFF wakeup strictly on P0.02 (IMU_INT1) and P0.03
 * (BTN_AIR_ACT_N) with irq_lock() protection against GPIOTE sense inversion,
 * then invoke sys_poweroff().
 */
void power_enter_system_off(bool wake_on_imu, bool wake_on_btn);

#ifdef __cplusplus
}
#endif

#endif /* SPEN_PHANTOM_POWER_ADC_H_ */
