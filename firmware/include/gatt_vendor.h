/*
 * S-Pen Phantom — Vendor GATT Service Public API
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SPEN_PHANTOM_GATT_VENDOR_H_
#define SPEN_PHANTOM_GATT_VENDOR_H_

#include <stdbool.h>
#include <stdint.h>

#include "imu_lsm6dsv16x.h"
#include "spen_phantom_gatt.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize Vendor GATT service state and register connection callbacks. */
int gatt_vendor_init(void);

/** Register full callback table (optional override of default wiring). */
void gatt_vendor_register_cbs(const gatt_vendor_cbs_t *cbs);

/** Register IMU_STREAM enable/disable notification callback (used by main.c). */
void gatt_vendor_register_stream_cb(void (*cb)(bool enabled));

/** Returns true when a connected client has enabled IMU_STREAM notifications. */
bool gatt_vendor_is_imu_stream_enabled(void);

/** Send an 8-byte EVENT_TX notification for a classified gesture. */
int gatt_vendor_notify_event(uint8_t gesture_code, uint8_t confidence, uint32_t ts_ms);

/** Send a 20-byte IMU_STREAM notification from a fresh IMU sample. */
int gatt_vendor_notify_imu(const struct imu_sample *sample);

/** Update the cached 16-byte STATUS value and notify subscribed clients. */
int gatt_vendor_update_status(uint16_t voltage_mv, uint8_t soc_pct,
			      bool charging, bool buzzer_allowed,
			      bool imu_120hz);

/** Send a 6-byte CONTROL_ACK notification for a processed CONTROL_RX command. */
int gatt_vendor_notify_ack(uint8_t cmd_id, uint8_t status, uint16_t detail);

#ifdef __cplusplus
}
#endif

#endif /* SPEN_PHANTOM_GATT_VENDOR_H_ */
