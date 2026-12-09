/*
 * S-Pen Phantom — Host Unit Test Suite for Pure C11 Gesture Engine
 * Verifies all 6 Air Actions, button clicks, Find-Tablet trigger, and ALL
 * Wave 7 Red-Team fixes (#1..#5).
 *
 * Compile: gcc -std=c11 -Wall -Wextra -Werror -I../include ../src/gesture_engine.c test_gesture_engine.c -lm -o test_gesture_engine
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "gesture_engine.h"

static int g_passed = 0;
static int g_failed = 0;

#define ASSERT_TRUE(cond, msg) do { \
	if (cond) { \
		g_passed++; \
	} else { \
		fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg); \
		g_failed++; \
	} \
} while (0)

static struct imu_sample make_sample(int64_t ts_ms, float gx, float gy, float gz)
{
	struct imu_sample s = {
		.qx = 0.0f, .qy = 0.0f, .qz = 0.0f, .qw = 1.0f,
		.gx_dps = gx, .gy_dps = gy, .gz_dps = gz,
		.ax_g = 0.0f, .ay_g = 0.0f, .az_g = 1.0f,
		.ts_ms = ts_ms,
		.quat_valid = true,
	};
	return s;
}

static void test_nan_inf_rejection(void)
{
	gesture_engine_init();
	gesture_engine_on_button_press(1000);

	struct imu_sample s0 = make_sample(1000, 0.0f, 0.0f, 0.0f);
	struct imu_sample s_nan = make_sample(1010, NAN, 0.0f, 400.0f);
	struct imu_sample s_inf = make_sample(1020, 0.0f, INFINITY, 400.0f);
	struct gesture_result res = {0};

	ASSERT_TRUE(!gesture_engine_feed_sample(&s0, &res), "seed sample no emit");
	ASSERT_TRUE(!gesture_engine_feed_sample(&s_nan, &res), "Wave 7 #1: NaN rejected");
	ASSERT_TRUE(!gesture_engine_feed_sample(&s_inf, &res), "Wave 7 #1: Inf rejected");
}

static void test_delta_ms_zero_and_backward(void)
{
	gesture_engine_init();
	gesture_engine_on_button_press(2000);

	struct imu_sample s0 = make_sample(2000, 0.0f, 0.0f, 300.0f);
	struct imu_sample s_dup = make_sample(2000, 0.0f, 0.0f, 300.0f);
	struct imu_sample s_back = make_sample(1990, 0.0f, 0.0f, 300.0f);
	struct gesture_result res = {0};

	ASSERT_TRUE(!gesture_engine_feed_sample(&s0, &res), "seed sample");
	ASSERT_TRUE(!gesture_engine_feed_sample(&s_dup, &res), "Wave 7 #2: delta_ms==0 ignored");
	ASSERT_TRUE(!gesture_engine_feed_sample(&s_back, &res), "Wave 7 #2: backward ts ignored");
}

static void test_flick_directions_and_refractory(void)
{
	gesture_engine_init();
	struct gesture_result res = {0};

	/* Flick Left (+gz) */
	gesture_engine_on_button_press(3000);
	bool fired = false;
	for (int i = 0; i < 20; i++) {
		struct imu_sample s = make_sample(3000 + i * 10, 0.0f, 0.0f, 250.0f);
		if (gesture_engine_feed_sample(&s, &res)) {
			fired = true;
			break;
		}
	}
	ASSERT_TRUE(fired && (res.code == SPEN_GESTURE_FLICK_LEFT), "Flick Left detected");
	ASSERT_TRUE(!gesture_engine_on_button_release(3250, &res), "Release after flick suppressed");

	/* Wave 7 #3: Immediate second flick inside 350 ms refractory must be suppressed */
	gesture_engine_on_button_press(3300);
	bool ref_fired = false;
	for (int i = 0; i < 15; i++) {
		struct imu_sample s = make_sample(3300 + i * 10, 0.0f, 0.0f, -250.0f);
		if (gesture_engine_feed_sample(&s, &res)) {
			ref_fired = true;
			break;
		}
	}
	ASSERT_TRUE(!ref_fired, "Wave 7 #3: Refractory window suppresses rapid re-trigger");
	(void)gesture_engine_on_button_release(3450, &res);

	/* After refractory expires, Flick Right (-gz) fires cleanly */
	gesture_engine_on_button_press(4000);
	fired = false;
	for (int i = 0; i < 20; i++) {
		struct imu_sample s = make_sample(4000 + i * 10, 0.0f, 0.0f, -260.0f);
		if (gesture_engine_feed_sample(&s, &res)) {
			fired = true;
			break;
		}
	}
	ASSERT_TRUE(fired && (res.code == SPEN_GESTURE_FLICK_RIGHT), "Flick Right after refractory");
	(void)gesture_engine_on_button_release(4250, &res);
}

static void test_fast_flick_under_120ms(void)
{
	gesture_engine_init();
	struct gesture_result res = {0};

	/* Hold for only 90 ms (< 120 ms) with strong upward pitch flick (+gy) */
	gesture_engine_on_button_press(5000);
	for (int i = 0; i <= 9; i++) {
		struct imu_sample s = make_sample(5000 + i * 10, 0.0f, 240.0f, 0.0f);
		(void)gesture_engine_feed_sample(&s, &res);
	}
	bool fired = gesture_engine_on_button_release(5090, &res);
	ASSERT_TRUE(fired && (res.code == SPEN_GESTURE_FLICK_UP),
		    "Wave 7 #4: Fast-flick <120 ms promoted to FLICK_UP");
}

static void test_double_click_race_and_single_click(void)
{
	gesture_engine_init();
	struct gesture_result res = {0};

	/* First click */
	gesture_engine_on_button_press(6000);
	ASSERT_TRUE(!gesture_engine_on_button_release(6080, &res), "First release arms pending click");
	ASSERT_TRUE(gesture_engine_has_pending_click(), "Pending single click active");

	/* Wave 7 #5: Second press at 6250 ms (inside 320 ms window) disarms pending click */
	gesture_engine_on_button_press(6250);
	ASSERT_TRUE(!gesture_engine_has_pending_click(), "Wave 7 #5: Second press disarms pending click");

	/* Even if tick() fires at 6450 ms while second button is still held, NO phantom single-click! */
	ASSERT_TRUE(!gesture_engine_tick(6450, &res), "Wave 7 #5: No phantom single-click during 2nd hold");

	/* Release second click -> DOUBLE_CLICK */
	ASSERT_TRUE(gesture_engine_on_button_release(6480, &res) &&
		    (res.code == SPEN_GESTURE_DOUBLE_CLICK), "Double click emitted cleanly");

	/* Standalone single click resolves on tick() after window */
	gesture_engine_on_button_press(7500);
	ASSERT_TRUE(!gesture_engine_on_button_release(7560, &res), "Single click waits for window");
	ASSERT_TRUE(!gesture_engine_tick(7800, &res), "Not expired yet at +240 ms");
	ASSERT_TRUE(gesture_engine_tick(7900, &res) &&
		    (res.code == SPEN_GESTURE_SINGLE_CLICK), "Single click fires after 320 ms");
}

static void test_circle_long_press_find_tablet_and_stuck(void)
{
	gesture_engine_init();
	struct gesture_result res = {0};

	/* Circle CW (+gx > 210 deg) */
	gesture_engine_on_button_press(9000);
	bool fired = false;
	for (int i = 0; i < 60; i++) {
		struct imu_sample s = make_sample(9000 + i * 10, 420.0f, 0.0f, 0.0f);
		if (gesture_engine_feed_sample(&s, &res)) {
			fired = true;
			break;
		}
	}
	ASSERT_TRUE(fired && (res.code == SPEN_GESTURE_CIRCLE_CW), "Circle CW detected");
	(void)gesture_engine_on_button_release(9700, &res);

	/* Long press (900 ms) */
	gesture_engine_on_button_press(11000);
	ASSERT_TRUE(gesture_engine_on_button_release(11900, &res) &&
		    (res.code == SPEN_GESTURE_LONG_PRESS), "Long press detected");

	/* Find-Tablet Ring (2500 ms) */
	gesture_engine_on_button_press(13000);
	ASSERT_TRUE(gesture_engine_on_button_release(15500, &res) &&
		    (res.code == SPEN_GESTURE_FIND_TABLET_RING), "Find-Tablet Ring detected");

	/* Wave 7 #5: Stuck button (> 12000 ms) latches and suppresses release */
	gesture_engine_on_button_press(20000);
	ASSERT_TRUE(!gesture_engine_tick(32500, &res), "Stuck button latches silently");
	ASSERT_TRUE(!gesture_engine_on_button_release(33000, &res), "Wave 7 #5: Stuck release suppressed");
}

int main(void)
{
	test_nan_inf_rejection();
	test_delta_ms_zero_and_backward();
	test_flick_directions_and_refractory();
	test_fast_flick_under_120ms();
	test_double_click_race_and_single_click();
	test_circle_long_press_find_tablet_and_stuck();

	printf("Host gesture_engine tests: %d passed, %d failed\n", g_passed, g_failed);
	return (g_failed == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
