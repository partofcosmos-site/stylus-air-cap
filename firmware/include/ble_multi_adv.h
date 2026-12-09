/*
 * S-Pen Phantom — Multi-Set BLE Advertising Manager
 * Manages 3 concurrent legacy-PDU advertising sets on nRF54L15 (NCS v3.3+):
 *   Set 0 (BT_ID_DEFAULT): Connectable BLE HOGP HID + Vendor GATT
 *   Set 1 (dedicated ID):  Non-connectable Apple Find My / OpenHaystack (28-byte P-224)
 *   Set 2 (dedicated ID):  Non-connectable Google Find Hub / FMDN (0xFEAA, 20-byte SECP160R1 EID)
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SPEN_PHANTOM_BLE_MULTI_ADV_H_
#define SPEN_PHANTOM_BLE_MULTI_ADV_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Apple Find My compressed NIST P-224 public key length (bytes). */
#define BLE_MULTI_ADV_FINDMY_KEY_LEN  28U

/** Google Find Hub Network (FHN / FMDN) 160-bit SECP160R1 EID length (bytes). */
#define BLE_MULTI_ADV_FHN_EID_LEN     20U

/** Google FHN frame type bytes (FHN Accessory Spec v1.3, Table 16). */
#define BLE_MULTI_ADV_FHN_FRAME_NORMAL 0x40U
#define BLE_MULTI_ADV_FHN_FRAME_UTP    0x41U

/** Active beacon bitmask returned by ble_multi_adv_get_beacon_mask(). */
#define BLE_MULTI_ADV_MASK_HID        (1U << 0)
#define BLE_MULTI_ADV_MASK_FINDMY     (1U << 1)
#define BLE_MULTI_ADV_MASK_FHN        (1U << 2)

/**
 * @brief Initialize multi-set BLE advertising subsystem.
 *
 * Must be called after bt_enable() and settings_load(). Allocates the
 * connectable HID/GATT advertising set (Set 0) and restores any persisted
 * Apple Find My key or Google FHN EID from Zephyr settings.
 *
 * @return 0 on success, negative errno otherwise.
 */
int ble_multi_adv_init(void);

/**
 * @brief Provision or rotate the 28-byte Apple Find My (P-224) public key.
 *
 * Derives Set 1's Random Static MAC from key[0..5] with MSB bits forced to
 * 0b11 (addr[5] |= 0xC0), persists the key under "spen/findmy_key", and
 * updates/starts Set 1 if beacons are running. Passing an all-zero key
 * disables and clears the Find My beacon.
 *
 * @param key 28-byte compressed P-224 public key.
 * @return 0 on success, negative errno otherwise.
 */
int ble_multi_adv_set_findmy_key(const uint8_t key[BLE_MULTI_ADV_FINDMY_KEY_LEN]);

/**
 * @brief Provision or rotate the 20-byte Google Find Hub (FMDN) EID.
 *
 * Persists the EID and hashed flags byte under "spen/fhn_eid", rotates Set 2's
 * random address (unless UTP mode is active), and updates/starts Set 2 if
 * beacons are running. Passing an all-zero EID disables and clears the FHN beacon.
 *
 * @param eid   20-byte SECP160R1 Ephemeral Identifier (Rx).
 * @param flags 1-byte FHN Hashed Flags (battery bits 5-6, UTP bit 7, XOR SHA256(r) LSB).
 * @return 0 on success, negative errno otherwise.
 */
int ble_multi_adv_set_fhn_eid(const uint8_t eid[BLE_MULTI_ADV_FHN_EID_LEN], uint8_t flags);

/**
 * @brief Update the Apple Find My status byte (battery / state bits) at runtime.
 *
 * @param status_byte Offline Finding status byte (octet 6 of the 31-byte AD).
 * @return 0 on success, negative errno otherwise.
 */
int ble_multi_adv_set_findmy_status(uint8_t status_byte);

/**
 * @brief Toggle Google FHN Unwanted Tracking Protection (UTP) frame mode.
 *
 * Switches FHN frame type between 0x40 (normal) and 0x41 (UTP active).
 *
 * @param utp_active true for 0x41 (UTP), false for 0x40 (normal).
 * @return 0 on success, negative errno otherwise.
 */
int ble_multi_adv_set_fhn_utp_mode(bool utp_active);

/**
 * @brief Switch Set 0 (HID/GATT) between fast (100 ms) and slow (500 ms) interval.
 *
 * @param fast true for 100 ms fast advertising, false for 500 ms slow advertising.
 * @return 0 on success, negative errno otherwise.
 */
int ble_multi_adv_set_hid_fast_mode(bool fast);

/**
 * @brief Return bitmask of currently active advertising sets.
 *
 * Bits: BLE_MULTI_ADV_MASK_HID (0x01), BLE_MULTI_ADV_MASK_FINDMY (0x02),
 * BLE_MULTI_ADV_MASK_FHN (0x04).
 *
 * @return Active advertising set bitmask.
 */
uint8_t ble_multi_adv_get_beacon_mask(void);

/**
 * @brief Start all enabled/provisioned advertising sets.
 *
 * Always starts Set 0 (HID/GATT) if not currently connected, plus Set 1
 * (Apple Find My) and Set 2 (Google FHN) if provisioned.
 *
 * @return 0 on success, negative errno on first failure.
 */
int ble_multi_adv_start_all(void);

/**
 * @brief Stop all active advertising sets cleanly.
 *
 * @return 0 on success, negative errno on first failure.
 */
int ble_multi_adv_stop_all(void);

#ifdef __cplusplus
}
#endif

#endif /* SPEN_PHANTOM_BLE_MULTI_ADV_H_ */
