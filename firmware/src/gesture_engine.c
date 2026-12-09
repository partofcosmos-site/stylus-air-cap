/*
 * S-Pen Phantom — Pure C11 On-Chip 6-DOF Air Actions & Button Gesture Classifier
 * Zero RTOS dependencies: compiles identically on nRF54L15 Zephyr and host GCC.
 *
 * Wave 7 Red-Team Fixes Baked In:
 *   #1: isfinite() guard on every float input (gx, gy, gz, ax, ay, az, qx..qw).
 *   #2: delta_ms <= 0 guard (rejects duplicate/backward timestamps; clamps >100 ms gaps).
 *   #3: Rollover-safe signed elapsed-time refractory window (350 ms).
 *   #4: Fast-flick (< 120 ms) state promotion so crisp quick flicks never misclassify
 *       as single-click.
 *   #5: Double-click expiry race fix (second press disarms pending single-click
 *       immediately) + stuck-button (> 12 s) latch protection.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "gesture_engine.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#define MAX_INTEGRATION_DT_MS  100
#define FAST_FLICK_ANGLE_DEG   18.0f

struct gesture_ctx {
	bool btn_held;
	bool gesture_emitted_this_hold;
	bool stuck_latched;

	int64_t btn_press_ms;

	/* Double-click FSM (Wave 7 Fix #5) */
	bool pending_single_click;
	int64_t pending_click_ts_ms;
	bool second_click_armed;

	/* Refractory tracking (Wave 7 Fix #3) */
	bool has_emitted_any;
	int64_t last_emit_ms;

	/* Integration accumulators */
	bool has_prev_sample;
	int64_t prev_sample_ms;
	float int_pitch_deg; /* gy (up/down) */
	float int_yaw_deg;   /* gz (left/right) */
	float int_roll_deg;  /* gx (circle CW/CCW) */
	float peak_pitch_dps;
	float peak_yaw_dps;
	float peak_roll_dps;
};

static struct gesture_ctx g_ctx;

static void clear_motion_accumulators(void)
{
	g_ctx.has_prev_sample = false;
	g_ctx.prev_sample_ms = 0;
	g_ctx.int_pitch_deg = 0.0f;
	g_ctx.int_yaw_deg = 0.0f;
	g_ctx.int_roll_deg = 0.0f;
	g_ctx.peak_pitch_dps = 0.0f;
	g_ctx.peak_yaw_dps = 0.0f;
	g_ctx.peak_roll_dps = 0.0f;
}

/* Wave 7 Fix #3: Rollover-safe signed elapsed-time check */
static bool is_in_refractory(int64_t now_ms)
{
	if (!g_ctx.has_emitted_any) {
		return false;
	}
	int64_t elapsed = now_ms - g_ctx.last_emit_ms;
	return (elapsed >= 0) && (elapsed < GESTURE_REFRACTORY_MS);
}

static void record_emit(int64_t now_ms, uint8_t code, uint8_t conf,
			struct gesture_result *out)
{
	g_ctx.has_emitted_any = true;
	g_ctx.last_emit_ms = now_ms;
	if (out != NULL) {
		out->code = code;
		out->confidence = conf;
	}
}

static uint8_t classify_dominant_motion(float angle_thresh, float rate_thresh,
					uint8_t *conf_out)
{
	float abs_yaw   = fabsf(g_ctx.int_yaw_deg);
	float abs_pitch = fabsf(g_ctx.int_pitch_deg);
	float abs_roll  = fabsf(g_ctx.int_roll_deg);

	/* Circle gestures require sustained roll integration */
	if ((abs_roll >= GESTURE_CIRCLE_ANGLE_THRESH_DEG) &&
	    (abs_roll >= abs_yaw) && (abs_roll >= abs_pitch)) {
		float ratio = abs_roll / GESTURE_CIRCLE_ANGLE_THRESH_DEG;
		uint8_t conf = (ratio > 1.25f) ? 98U : (uint8_t)(78.0f + (ratio - 1.0f) * 80.0f);
		if (conf_out != NULL) {
			*conf_out = conf;
		}
		return (g_ctx.int_roll_deg >= 0.0f)
			? (uint8_t)SPEN_GESTURE_CIRCLE_CW
			: (uint8_t)SPEN_GESTURE_CIRCLE_CCW;
	}

	/* Directional flicks: yaw (left/right) vs pitch (up/down) */
	if ((abs_yaw >= angle_thresh) && (abs_yaw >= abs_pitch) &&
	    (g_ctx.peak_yaw_dps >= rate_thresh)) {
		float ratio = abs_yaw / angle_thresh;
		uint8_t conf = (ratio > 1.5f) ? 96U : (uint8_t)(76.0f + (ratio - 1.0f) * 40.0f);
		if (conf_out != NULL) {
			*conf_out = conf;
		}
		return (g_ctx.int_yaw_deg > 0.0f)
			? (uint8_t)SPEN_GESTURE_FLICK_LEFT
			: (uint8_t)SPEN_GESTURE_FLICK_RIGHT;
	}

	if ((abs_pitch >= angle_thresh) && (abs_pitch > abs_yaw) &&
	    (g_ctx.peak_pitch_dps >= rate_thresh)) {
		float ratio = abs_pitch / angle_thresh;
		uint8_t conf = (ratio > 1.5f) ? 96U : (uint8_t)(76.0f + (ratio - 1.0f) * 40.0f);
		if (conf_out != NULL) {
			*conf_out = conf;
		}
		return (g_ctx.int_pitch_deg > 0.0f)
			? (uint8_t)SPEN_GESTURE_FLICK_UP
			: (uint8_t)SPEN_GESTURE_FLICK_DOWN;
	}

	return (uint8_t)SPEN_GESTURE_NONE;
}

int gesture_engine_init(void)
{
	gesture_engine_reset();
	return 0;
}

void gesture_engine_reset(void)
{
	memset(&g_ctx, 0, sizeof(g_ctx));
}

void gesture_engine_on_button_press(int64_t now_ms)
{
	/* Wave 7 Fix #5: If a second press arrives inside the double-click window,
	 * immediately disarm pending_single_click so tick() cannot race-fire it. */
	if (g_ctx.pending_single_click) {
		int64_t gap = now_ms - g_ctx.pending_click_ts_ms;
		if ((gap >= 0) && (gap <= GESTURE_DOUBLE_CLICK_WINDOW_MS)) {
			g_ctx.second_click_armed = true;
		} else {
			g_ctx.second_click_armed = false;
		}
		g_ctx.pending_single_click = false;
	} else {
		g_ctx.second_click_armed = false;
	}

	g_ctx.btn_held = true;
	g_ctx.gesture_emitted_this_hold = false;
	g_ctx.stuck_latched = false;
	g_ctx.btn_press_ms = now_ms;
	clear_motion_accumulators();
}

bool gesture_engine_feed_sample(const struct imu_sample *sample, struct gesture_result *out)
{
	if ((sample == NULL) || !g_ctx.btn_held || g_ctx.stuck_latched) {
		return false;
	}

	/* Wave 7 Fix #1: Reject any sample containing NaN or Inf */
	if (!isfinite(sample->gx_dps) || !isfinite(sample->gy_dps) || !isfinite(sample->gz_dps) ||
	    !isfinite(sample->ax_g)   || !isfinite(sample->ay_g)   || !isfinite(sample->az_g) ||
	    !isfinite(sample->qx)     || !isfinite(sample->qy)     ||
	    !isfinite(sample->qz)     || !isfinite(sample->qw)) {
		return false;
	}

	/* Wave 7 Fix #5: Stuck-button safeguard (> 12 s) */
	int64_t hold_ms = sample->ts_ms - g_ctx.btn_press_ms;
	if (hold_ms >= GESTURE_STUCK_BTN_TIMEOUT_MS) {
		g_ctx.stuck_latched = true;
		clear_motion_accumulators();
		return false;
	}

	if (!g_ctx.has_prev_sample) {
		g_ctx.has_prev_sample = true;
		g_ctx.prev_sample_ms = sample->ts_ms;
		return false;
	}

	/* Wave 7 Fix #2: delta_ms <= 0 guard */
	int64_t delta_ms = sample->ts_ms - g_ctx.prev_sample_ms;
	if (delta_ms <= 0) {
		return false;
	}
	g_ctx.prev_sample_ms = sample->ts_ms;

	if (delta_ms > MAX_INTEGRATION_DT_MS) {
		delta_ms = MAX_INTEGRATION_DT_MS;
	}

	float dt_s = (float)delta_ms * 0.001f;
	g_ctx.int_roll_deg  += sample->gx_dps * dt_s;
	g_ctx.int_pitch_deg += sample->gy_dps * dt_s;
	g_ctx.int_yaw_deg   += sample->gz_dps * dt_s;

	float abs_gx = fabsf(sample->gx_dps);
	float abs_gy = fabsf(sample->gy_dps);
	float abs_gz = fabsf(sample->gz_dps);
	if (abs_gx > g_ctx.peak_roll_dps)  { g_ctx.peak_roll_dps = abs_gx; }
	if (abs_gy > g_ctx.peak_pitch_dps) { g_ctx.peak_pitch_dps = abs_gy; }
	if (abs_gz > g_ctx.peak_yaw_dps)   { g_ctx.peak_yaw_dps = abs_gz; }

	if (g_ctx.gesture_emitted_this_hold || is_in_refractory(sample->ts_ms)) {
		return false;
	}

	uint8_t conf = 0U;
	uint8_t code = classify_dominant_motion(GESTURE_FLICK_ANGLE_THRESH_DEG,
						GESTURE_FLICK_RATE_THRESH_DPS,
						&conf);
	if (code != (uint8_t)SPEN_GESTURE_NONE) {
		g_ctx.gesture_emitted_this_hold = true;
		g_ctx.second_click_armed = false;
		g_ctx.pending_single_click = false;
		record_emit(sample->ts_ms, code, conf, out);
		return true;
	}

	return false;
}

bool gesture_engine_on_button_release(int64_t now_ms, struct gesture_result *out)
{
	if (!g_ctx.btn_held) {
		return false;
	}

	int64_t hold_ms = now_ms - g_ctx.btn_press_ms;
	bool was_stuck = g_ctx.stuck_latched;
	bool already_emitted = g_ctx.gesture_emitted_this_hold;
	bool second_armed = g_ctx.second_click_armed;

	g_ctx.btn_held = false;
	g_ctx.stuck_latched = false;
	g_ctx.gesture_emitted_this_hold = false;
	g_ctx.second_click_armed = false;

	if (was_stuck || already_emitted || (hold_ms < 0)) {
		clear_motion_accumulators();
		return false;
	}

	/* Wave 7 Fix #4: Fast-flick (< 120 ms) state promotion */
	if (hold_ms < GESTURE_FAST_FLICK_MAX_MS) {
		uint8_t conf = 0U;
		uint8_t fast_code = classify_dominant_motion(FAST_FLICK_ANGLE_DEG,
							     GESTURE_FLICK_RATE_THRESH_DPS,
							     &conf);
		if ((fast_code != (uint8_t)SPEN_GESTURE_NONE) && !is_in_refractory(now_ms)) {
			g_ctx.pending_single_click = false;
			clear_motion_accumulators();
			record_emit(now_ms, fast_code, conf, out);
			return true;
		}
	}

	clear_motion_accumulators();

	if (hold_ms >= GESTURE_FIND_TABLET_MIN_MS) {
		g_ctx.pending_single_click = false;
		record_emit(now_ms, (uint8_t)SPEN_GESTURE_FIND_TABLET_RING, 100U, out);
		return true;
	}

	if (hold_ms >= GESTURE_LONG_PRESS_MIN_MS) {
		g_ctx.pending_single_click = false;
		record_emit(now_ms, (uint8_t)SPEN_GESTURE_LONG_PRESS, 95U, out);
		return true;
	}

	if (second_armed) {
		g_ctx.pending_single_click = false;
		record_emit(now_ms, (uint8_t)SPEN_GESTURE_DOUBLE_CLICK, 95U, out);
		return true;
	}

	/* Arm pending single-click until double-click window expires */
	g_ctx.pending_single_click = true;
	g_ctx.pending_click_ts_ms = now_ms;
	return false;
}

bool gesture_engine_tick(int64_t now_ms, struct gesture_result *out)
{
	/* Wave 7 Fix #5: Stuck-button timeout even if IMU samples pause */
	if (g_ctx.btn_held && !g_ctx.stuck_latched) {
		int64_t hold_ms = now_ms - g_ctx.btn_press_ms;
		if (hold_ms >= GESTURE_STUCK_BTN_TIMEOUT_MS) {
			g_ctx.stuck_latched = true;
			clear_motion_accumulators();
		}
		return false;
	}

	/* Resolve pending single-click strictly when button is NOT held */
	if (g_ctx.pending_single_click && !g_ctx.btn_held) {
		int64_t elapsed = now_ms - g_ctx.pending_click_ts_ms;
		if (elapsed >= GESTURE_DOUBLE_CLICK_WINDOW_MS) {
			g_ctx.pending_single_click = false;
			record_emit(now_ms, (uint8_t)SPEN_GESTURE_SINGLE_CLICK, 92U, out);
			return true;
		}
	}

	return false;
}

bool gesture_engine_has_pending_click(void)
{
	return g_ctx.pending_single_click;
}
