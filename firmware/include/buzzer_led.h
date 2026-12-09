/*
 * S-Pen Phantom — PWM20 Piezo Buzzer & RGB Status LED Controller
 * Hardware: PWM20 ch0=LED_R (P1.00), ch1=BUZZER (P1.01), ch2=LED_G (P1.02), ch3=LED_B (P1.03)
 * Safety constraints:
 *   - Piezo drive locked at 4000 Hz resonant frequency.
 *   - Duty cycle strictly capped at <= 25% to protect 12 mAh LiPo from peak current sag.
 *   - Hardware/firmware brownout interlock disables buzzer when VBAT < 3.50 V.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SPEN_PHANTOM_BUZZER_LED_H_
#define SPEN_PHANTOM_BUZZER_LED_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BUZZER_FREQ_HZ            4000U
#define BUZZER_MAX_DUTY_PCT       25U
#define BUZZER_BROWNOUT_MV        3500U

/** Initialize PWM20 channels for RGB LED and 4 kHz piezo buzzer (all off). */
int buzzer_led_init(void);

/** Enable or inhibit piezo buzzer output (called by battery brownout monitor). */
void buzzer_led_set_buzzer_enabled(bool enabled);

/** Query current buzzer interlock state. */
bool buzzer_led_is_buzzer_enabled(void);

/** Set RGB LED intensity (0..255 per channel). */
int buzzer_led_set_rgb(uint8_t r, uint8_t g, uint8_t b);

/** Turn off all LEDs and silence the piezo buzzer immediately. */
void buzzer_led_all_off(void);

/** Trigger brief non-blocking visual + piezo confirmation for a gesture opcode. */
void buzzer_led_indicate_gesture(uint8_t gesture_code);

/**
 * Trigger Find-My-Pen audible/visual ring pattern (from CONTROL_RX 0x02).
 * Returns -EPERM if brownout interlock (< 3.50 V) is active.
 */
int buzzer_led_find_pen_ring(uint8_t pattern_id, uint16_t duration_ms);

#ifdef __cplusplus
}
#endif

#endif /* SPEN_PHANTOM_BUZZER_LED_H_ */
