/*
 * S-Pen Phantom — 3-Report Composite BLE HOGP HID Air Actions Service
 * Zero-root native HID over GATT (0x1812):
 *   Report ID 1: Keyboard (8 bytes: modifier, reserved, 6 keycodes)
 *   Report ID 2: Consumer Control (2 bytes: 16-bit Consumer Usage)
 *   Report ID 3: Mouse (4 bytes: buttons, dx, dy, wheel)
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SPEN_PHANTOM_HID_AIR_ACTIONS_H_
#define SPEN_PHANTOM_HID_AIR_ACTIONS_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize BLE HOGP service and connection tracking. */
int hid_air_actions_init(void);

/** Select active Air Actions profile (enum spen_air_profile: 0..3). */
int hid_air_actions_set_profile(uint8_t profile_id);

/** Return currently active Air Actions profile ID (0..3). */
uint8_t hid_air_actions_get_profile(void);

/**
 * Translate a classified gesture opcode (0x10..0x31) into the active profile's
 * native HID Keyboard / Consumer Control / Mouse report sequence and transmit.
 */
int hid_air_actions_send_gesture(uint8_t gesture_code);

#ifdef __cplusplus
}
#endif

#endif /* SPEN_PHANTOM_HID_AIR_ACTIONS_H_ */
