/*
 * S-Pen Phantom — PWM20 Piezo Buzzer & RGB Status LED Controller
 * Hardware: PWM20 ch0=LED_R (P1.00), ch1=BUZZER (P1.01), ch2=LED_G (P1.02), ch3=LED_B (P1.03)
 *
 * Safety Interlocks:
 *   - Piezo locked to 4000 Hz (250,000 ns period).
 *   - Duty cycle strictly capped at <= 25% (<= 62,500 ns pulse) to protect 12 mAh LiPo.
 *   - Brownout interlock disables piezo whenever VBAT < 3.50 V (3.60 V hysteresis in main.c).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "buzzer_led.h"
#include "spen_phantom_gatt.h"

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

LOG_MODULE_REGISTER(spen_buzled, LOG_LEVEL_INF);

#define LED_R_NODE  DT_ALIAS(led_r)
#define LED_G_NODE  DT_ALIAS(led_g)
#define LED_B_NODE  DT_ALIAS(led_b)
#define BUZZER_NODE DT_ALIAS(buzzer)

BUILD_ASSERT(DT_NODE_HAS_STATUS(LED_R_NODE, okay), "led-r alias missing");
BUILD_ASSERT(DT_NODE_HAS_STATUS(LED_G_NODE, okay), "led-g alias missing");
BUILD_ASSERT(DT_NODE_HAS_STATUS(LED_B_NODE, okay), "led-b alias missing");
BUILD_ASSERT(DT_NODE_HAS_STATUS(BUZZER_NODE, okay), "buzzer alias missing");

static const struct pwm_dt_spec pwm_r   = PWM_DT_SPEC_GET(LED_R_NODE);
static const struct pwm_dt_spec pwm_g   = PWM_DT_SPEC_GET(LED_G_NODE);
static const struct pwm_dt_spec pwm_b   = PWM_DT_SPEC_GET(LED_B_NODE);
static const struct pwm_dt_spec pwm_buz = PWM_DT_SPEC_GET(BUZZER_NODE);

#define LED_PWM_PERIOD_NS     1000000U /* 1 kHz flicker-free RGB PWM */
#define BUZ_PWM_PERIOD_NS     250000U  /* 4000 Hz resonant piezo period */
#define BUZ_MAX_PULSE_NS      ((BUZ_PWM_PERIOD_NS * BUZZER_MAX_DUTY_PCT) / 100U) /* 62500 ns */
#define FIND_RING_MAX_MS      15000U

static atomic_t g_buzzer_enabled = ATOMIC_INIT(1);
static struct k_work_delayable g_auto_off_work;

static void set_buzzer_duty_pct(uint8_t duty_pct)
{
	if (!atomic_get(&g_buzzer_enabled) || (duty_pct == 0U)) {
		(void)pwm_set_dt(&pwm_buz, BUZ_PWM_PERIOD_NS, 0U);
		return;
	}

	if (duty_pct > BUZZER_MAX_DUTY_PCT) {
		duty_pct = BUZZER_MAX_DUTY_PCT;
	}

	uint32_t pulse_ns = (BUZ_PWM_PERIOD_NS * (uint32_t)duty_pct) / 100U;
	if (pulse_ns > BUZ_MAX_PULSE_NS) {
		pulse_ns = BUZ_MAX_PULSE_NS;
	}
	(void)pwm_set_dt(&pwm_buz, BUZ_PWM_PERIOD_NS, pulse_ns);
}

static void auto_off_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);
	buzzer_led_all_off();
}

int buzzer_led_init(void)
{
	if (!pwm_is_ready_dt(&pwm_r) || !pwm_is_ready_dt(&pwm_g) ||
	    !pwm_is_ready_dt(&pwm_b) || !pwm_is_ready_dt(&pwm_buz)) {
		LOG_ERR("PWM20 channels not ready");
		return -ENODEV;
	}

	k_work_init_delayable(&g_auto_off_work, auto_off_work_handler);
	atomic_set(&g_buzzer_enabled, 1);
	buzzer_led_all_off();
	return 0;
}

void buzzer_led_set_buzzer_enabled(bool enabled)
{
	atomic_set(&g_buzzer_enabled, enabled ? 1 : 0);
	if (!enabled) {
		(void)pwm_set_dt(&pwm_buz, BUZ_PWM_PERIOD_NS, 0U);
	}
}

bool buzzer_led_is_buzzer_enabled(void)
{
	return atomic_get(&g_buzzer_enabled) != 0;
}

int buzzer_led_set_rgb(uint8_t r, uint8_t g, uint8_t b)
{
	int err = 0;
	uint32_t pr = ((uint32_t)r * LED_PWM_PERIOD_NS) / 255U;
	uint32_t pg = ((uint32_t)g * LED_PWM_PERIOD_NS) / 255U;
	uint32_t pb = ((uint32_t)b * LED_PWM_PERIOD_NS) / 255U;

	err |= pwm_set_dt(&pwm_r, LED_PWM_PERIOD_NS, pr);
	err |= pwm_set_dt(&pwm_g, LED_PWM_PERIOD_NS, pg);
	err |= pwm_set_dt(&pwm_b, LED_PWM_PERIOD_NS, pb);
	return err;
}

void buzzer_led_all_off(void)
{
	(void)pwm_set_dt(&pwm_buz, BUZ_PWM_PERIOD_NS, 0U);
	(void)buzzer_led_set_rgb(0U, 0U, 0U);
}

void buzzer_led_indicate_gesture(uint8_t gesture_code)
{
	if ((gesture_code >= SPEN_GESTURE_FLICK_LEFT) &&
	    (gesture_code <= SPEN_GESTURE_CIRCLE_CCW)) {
		(void)buzzer_led_set_rgb(0U, 120U, 255U); /* Cyan-blue for 6-DOF flick/circle */
		set_buzzer_duty_pct(20U);
		k_work_reschedule(&g_auto_off_work, K_MSEC(45));
	} else if ((gesture_code >= SPEN_GESTURE_SINGLE_CLICK) &&
		   (gesture_code <= SPEN_GESTURE_LONG_PRESS)) {
		(void)buzzer_led_set_rgb(0U, 200U, 80U); /* Emerald for click/press */
		set_buzzer_duty_pct(15U);
		k_work_reschedule(&g_auto_off_work, K_MSEC(30));
	} else if (gesture_code == SPEN_GESTURE_FIND_TABLET_RING) {
		(void)buzzer_led_set_rgb(255U, 90U, 0U); /* Signal orange for Find-Tablet */
		set_buzzer_duty_pct(25U);
		k_work_reschedule(&g_auto_off_work, K_MSEC(250));
	}
}

int buzzer_led_find_pen_ring(uint8_t pattern_id, uint16_t duration_ms)
{
	if (duration_ms == 0U) {
		k_work_cancel_delayable(&g_auto_off_work);
		buzzer_led_all_off();
		return 0;
	}

	if (!buzzer_led_is_buzzer_enabled()) {
		/* Brownout interlock active (< 3.50 V): flash red LED only, refuse piezo */
		(void)buzzer_led_set_rgb(255U, 0U, 0U);
		k_work_reschedule(&g_auto_off_work, K_MSEC(300));
		return -EPERM;
	}

	if (duration_ms > FIND_RING_MAX_MS) {
		duration_ms = FIND_RING_MAX_MS;
	}

	/* Visual beacon + 4 kHz piezo strictly capped at <= 25% duty */
	(void)buzzer_led_set_rgb(255U, (pattern_id & 1U) ? 160U : 40U, 0U);
	set_buzzer_duty_pct(BUZZER_MAX_DUTY_PCT);
	k_work_reschedule(&g_auto_off_work, K_MSEC(duration_ms));
	return 0;
}
