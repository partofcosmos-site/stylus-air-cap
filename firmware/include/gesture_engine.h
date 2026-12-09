/*
 * S-Pen Phantom — Pure C11 On-Chip 6-DOF Air Actions & Button Gesture Classifier
 * Zero Zephyr RTOS dependencies: compiles identically on nRF54L15 and host GCC.
 *
 * Includes all Wave 7 Red-Team fixes (#1..#5):
 *   #1: isfinite() guard on all gyro/accel/quaternion inputs (rejects NaN/Inf).
 *   #2: delta_ms == 0 / backward-timestamp guard (prevents divide-by-zero & bad integration).
 *   #3: Rollover-safe signed elapsed-time refractory window (350 ms).
 *   #4: Fast-flick (< 120 ms) state promotion when peak angular velocity exceeds threshold.
 *   #5: Double-click expiry race fix + stuck-button (> 12 s) timeout safeguard.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SPEN_PHANTOM_GESTURE_ENGINE_H_
#define SPEN_PHANTOM_GESTURE_ENGINE_H_

#include <stdbool.h>
#include <stdint.h>

#include "imu_lsm6dsv16x.h"
#include "spen_phantom_gatt.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Gesture classification thresholds (tuned for 120 Hz LSM6DSV16X). */
#define GESTURE_FAST_FLICK_MAX_MS       120
#define GESTURE_FLICK_RATE_THRESH_DPS   145.0f
#define GESTURE_FLICK_ANGLE_THRESH_DEG  28.0f
#define GESTURE_CIRCLE_ANGLE_THRESH_DEG 210.0f
#define GESTURE_DOUBLE_CLICK_WINDOW_MS  320
#define GESTURE_LONG_PRESS_MIN_MS       650
#define GESTURE_FIND_TABLET_MIN_MS      2200
#define GESTURE_STUCK_BTN_TIMEOUT_MS    12000
#define GESTURE_REFRACTORY_MS           350

/** Result emitted when a gesture or button action is classified. */
struct gesture_result {
	uint8_t code;       /* enum spen_gesture_opcode (0x10..0x31) */
	uint8_t confidence; /* 0..100 */
};

/** Initialize classifier state to clean defaults. */
int gesture_engine_init(void);

/** Reset transient motion accumulators and button FSM. */
void gesture_engine_reset(void);

/** Notify classifier that BTN_AIR_ACT_N was pressed at monotonic timestamp now_ms. */
void gesture_engine_on_button_press(int64_t now_ms);

/**
 * Notify classifier that BTN_AIR_ACT_N was released at now_ms.
 * Returns true and populates *out if an immediate action (flick, double-click,
 * long-press, or Find-Tablet trigger) is ready; single-click waits for double-click
 * window expiry via gesture_engine_tick() unless already promoted.
 */
bool gesture_engine_on_button_release(int64_t now_ms, struct gesture_result *out);

/**
 * Feed a 120 Hz IMU sample while button is held.
 * Returns true and populates *out if an in-flight Air Action (flick or circle)
 * or stuck-button timeout fires.
 */
bool gesture_engine_feed_sample(const struct imu_sample *sample, struct gesture_result *out);

/**
 * Periodic housekeeping tick (safe to call anytime with current monotonic ms).
 * Resolves pending single-click after GESTURE_DOUBLE_CLICK_WINDOW_MS expires
 * and clears stuck-button latch after GESTURE_STUCK_BTN_TIMEOUT_MS.
 */
bool gesture_engine_tick(int64_t now_ms, struct gesture_result *out);

/** Query whether a single-click is currently pending double-click expiry. */
bool gesture_engine_has_pending_click(void);

#ifdef __cplusplus
}
#endif

#endif /* SPEN_PHANTOM_GESTURE_ENGINE_H_ */
