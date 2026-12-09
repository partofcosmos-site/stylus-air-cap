/*
 * S-Pen Phantom — Canonical Vendor GATT Protocol Definitions
 * Single Source of Truth shared across Zephyr C firmware, Android Kotlin,
 * Web-BLE verifier, and Python provisioning tools.
 *
 * Canonical 128-bit UUID base: 5048000x-5350-454e-a170-7068616e746f
 *   50480001-... : Primary Vendor Service
 *   50480002-... : EVENT_TX    (Notify, 8 B)
 *   50480003-... : IMU_STREAM  (Notify, 20 B)
 *   50480004-... : STATUS      (Read / Notify, 16 B)
 *   50480005-... : CONTROL_RX  (Write / Write-No-Resp, 2..29 B)
 *   50480006-... : CONTROL_ACK (Notify, 6 B)
 *
 * All multi-byte fields are strictly Little-Endian.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SPEN_PHANTOM_GATT_H_
#define SPEN_PHANTOM_GATT_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __ZEPHYR__
#include <zephyr/bluetooth/uuid.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* -------------------------------------------------------------------------
 * Firmware Version Constants
 * ------------------------------------------------------------------------- */
#define SPEN_FW_VERSION_MAJOR 1U
#define SPEN_FW_VERSION_MINOR 0U
#define SPEN_FW_VERSION_PATCH 0U

/* -------------------------------------------------------------------------
 * Canonical 128-bit UUID Definitions (Zephyr BT_UUID_128_ENCODE -> LE bytes)
 * ------------------------------------------------------------------------- */
#define SPEN_UUID_STR_SERVICE     "50480001-5350-454e-a170-7068616e746f"
#define SPEN_UUID_STR_EVENT_TX    "50480002-5350-454e-a170-7068616e746f"
#define SPEN_UUID_STR_IMU_STREAM  "50480003-5350-454e-a170-7068616e746f"
#define SPEN_UUID_STR_STATUS      "50480004-5350-454e-a170-7068616e746f"
#define SPEN_UUID_STR_CONTROL_RX  "50480005-5350-454e-a170-7068616e746f"
#define SPEN_UUID_STR_CONTROL_ACK "50480006-5350-454e-a170-7068616e746f"

#ifdef __ZEPHYR__
#define SPEN_PHANTOM_SVC_UUID_VAL \
	BT_UUID_128_ENCODE(0x50480001, 0x5350, 0x454e, 0xa170, 0x7068616e746f)
#define SPEN_PHANTOM_EVENT_TX_UUID_VAL \
	BT_UUID_128_ENCODE(0x50480002, 0x5350, 0x454e, 0xa170, 0x7068616e746f)
#define SPEN_PHANTOM_IMU_STREAM_UUID_VAL \
	BT_UUID_128_ENCODE(0x50480003, 0x5350, 0x454e, 0xa170, 0x7068616e746f)
#define SPEN_PHANTOM_STATUS_UUID_VAL \
	BT_UUID_128_ENCODE(0x50480004, 0x5350, 0x454e, 0xa170, 0x7068616e746f)
#define SPEN_PHANTOM_CONTROL_RX_UUID_VAL \
	BT_UUID_128_ENCODE(0x50480005, 0x5350, 0x454e, 0xa170, 0x7068616e746f)
#define SPEN_PHANTOM_CONTROL_ACK_UUID_VAL \
	BT_UUID_128_ENCODE(0x50480006, 0x5350, 0x454e, 0xa170, 0x7068616e746f)

/* Alias consumed by ble_multi_adv.c */
#define SPEN_VENDOR_SVC_UUID_VAL SPEN_PHANTOM_SVC_UUID_VAL
#endif

/* -------------------------------------------------------------------------
 * Gesture Opcodes (0x10..0x31)
 * ------------------------------------------------------------------------- */
enum spen_gesture_opcode {
	SPEN_GESTURE_NONE             = 0x00U,
	/* 6-DOF Air Actions (0x10..0x15) */
	SPEN_GESTURE_FLICK_LEFT       = 0x10U,
	SPEN_GESTURE_FLICK_RIGHT      = 0x11U,
	SPEN_GESTURE_FLICK_UP         = 0x12U,
	SPEN_GESTURE_FLICK_DOWN       = 0x13U,
	SPEN_GESTURE_CIRCLE_CW        = 0x14U,
	SPEN_GESTURE_CIRCLE_CCW       = 0x15U,
	/* Tactile Button Actions (0x20..0x22) */
	SPEN_GESTURE_SINGLE_CLICK     = 0x20U,
	SPEN_GESTURE_DOUBLE_CLICK     = 0x21U,
	SPEN_GESTURE_LONG_PRESS       = 0x22U,
	/* Bidirectional Find-My-Tablet Triggers (0x30..0x31) */
	SPEN_GESTURE_FIND_TABLET_RING = 0x30U,
	SPEN_GESTURE_FIND_TABLET_STOP = 0x31U,
};

/* -------------------------------------------------------------------------
 * Air Actions Profiles (0..3)
 * ------------------------------------------------------------------------- */
enum spen_air_profile {
	SPEN_PROFILE_UNIVERSAL_MEDIA = 0U,
	SPEN_PROFILE_SAMSUNG_NOTES   = 1U,
	SPEN_PROFILE_CAMERA          = 2U,
	SPEN_PROFILE_PRESENTATION    = 3U,
	SPEN_PROFILE_COUNT           = 4U,
};

/* -------------------------------------------------------------------------
 * CONTROL_RX Command IDs (0x01..0x08)
 * ------------------------------------------------------------------------- */
enum spen_control_cmd {
	SPEN_CMD_SET_PROFILE    = 0x01U, /* [0x01, profile_id] (2 B) */
	SPEN_CMD_FIND_PEN_RING  = 0x02U, /* [0x02, pattern_id, dur_lo, dur_hi] (4 B) */
	SPEN_CMD_SET_IMU_STREAM = 0x03U, /* [0x03, enable(0|1)] (2 B) */
	SPEN_CMD_SET_LED_RGB    = 0x04U, /* [0x04, r, g, b] (4 B) */
	SPEN_CMD_SET_FINDMY_KEY = 0x05U, /* [0x05, key[28]] (29 B) */
	SPEN_CMD_SET_FHN_EID    = 0x06U, /* [0x06, eid[20], flags] (22 B) */
	SPEN_CMD_SET_FHN_UTP    = 0x07U, /* [0x07, utp_enable(0|1)] (2 B) */
	SPEN_CMD_SYSTEM_RESET   = 0x08U, /* [0x08, magic=0xA5] (2 B) */
};

#define SPEN_CMD_RESET_MAGIC        0xA5U
#define SPEN_CMD_FINDMY_KEY_LEN     28U
#define SPEN_CMD_FHN_EID_LEN        20U

/* CONTROL_ACK status codes */
enum spen_ack_status {
	SPEN_ACK_OK       = 0x00U,
	SPEN_ACK_EINVAL   = 0x01U,
	SPEN_ACK_EBUSY    = 0x02U,
	SPEN_ACK_BROWNOUT = 0x03U,
	SPEN_ACK_EIO      = 0x04U,
	SPEN_ACK_ENOTSUP  = 0x05U,
};

/* STATUS state_flags bitfield */
#define SPEN_STATUS_FLAG_CHARGING       (1U << 0)
#define SPEN_STATUS_FLAG_BUZZER_ALLOWED (1U << 1)
#define SPEN_STATUS_FLAG_IMU_120HZ      (1U << 2)
#define SPEN_STATUS_FLAG_CONNECTED      (1U << 3)

/* -------------------------------------------------------------------------
 * Packed Wire Structs (Strictly Little-Endian, Verified Sizes)
 * ------------------------------------------------------------------------- */
#define SPEN_PACKED __attribute__((packed))

/** EVENT_TX notification payload (8 bytes). */
typedef struct SPEN_PACKED {
	uint8_t opcode;      /* offset 0: enum spen_gesture_opcode (0x10..0x31) */
	uint8_t confidence;  /* offset 1: classifier confidence 0..100 */
	uint8_t profile_id;  /* offset 2: active Air Actions profile 0..3 */
	uint8_t flags;       /* offset 3: reserved / bit0=hid_sent */
	uint32_t ts_ms;      /* offset 4..7: uptime timestamp in ms (LE) */
} spen_event_tx_pkt_t;

/** IMU_STREAM notification payload (20 bytes). */
typedef struct SPEN_PACKED {
	int16_t qx_q14;      /* offset 0..1:  SFLP quaternion X * 16384 */
	int16_t qy_q14;      /* offset 2..3:  SFLP quaternion Y * 16384 */
	int16_t qz_q14;      /* offset 4..5:  SFLP quaternion Z * 16384 */
	int16_t qw_q14;      /* offset 6..7:  SFLP quaternion W * 16384 */
	int16_t gx_dps10;    /* offset 8..9:  gyro X in 0.1 dps/LSB */
	int16_t gy_dps10;    /* offset 10..11: gyro Y in 0.1 dps/LSB */
	int16_t gz_dps10;    /* offset 12..13: gyro Z in 0.1 dps/LSB */
	int16_t ax_mg;       /* offset 14..15: accel X in mg */
	uint32_t ts_ms;      /* offset 16..19: uptime timestamp in ms (LE) */
} spen_imu_stream_pkt_t;

/** STATUS characteristic payload (16 bytes). */
typedef struct SPEN_PACKED {
	uint16_t batt_mv;        /* offset 0..1: battery voltage in mV (LE) */
	uint8_t soc_pct;         /* offset 2: state of charge 0..100% */
	uint8_t state_flags;     /* offset 3: SPEN_STATUS_FLAG_* bitmask */
	uint8_t active_profile;  /* offset 4: current Air Actions profile */
	uint8_t beacon_mask;     /* offset 5: bit0=HID, bit1=FindMy, bit2=FHN */
	uint8_t fw_major;        /* offset 6 */
	uint8_t fw_minor;        /* offset 7 */
	uint8_t fw_patch;        /* offset 8 */
	uint8_t reserved[3];     /* offset 9..11 */
	uint32_t uptime_s;       /* offset 12..15: uptime in seconds (LE) */
} spen_status_pkt_t;

/** CONTROL_ACK notification payload (6 bytes). */
typedef struct SPEN_PACKED {
	uint8_t cmd_id;      /* offset 0: echoed enum spen_control_cmd */
	uint8_t status;      /* offset 1: enum spen_ack_status */
	uint16_t detail;     /* offset 2..3: optional command-specific code (LE) */
	uint16_t seq;        /* offset 4..5: monotonically increasing ACK seq (LE) */
} spen_control_ack_pkt_t;

_Static_assert(sizeof(spen_event_tx_pkt_t) == 8U, "EVENT_TX must be 8 bytes");
_Static_assert(sizeof(spen_imu_stream_pkt_t) == 20U, "IMU_STREAM must be 20 bytes");
_Static_assert(sizeof(spen_status_pkt_t) == 16U, "STATUS must be 16 bytes");
_Static_assert(sizeof(spen_control_ack_pkt_t) == 6U, "CONTROL_ACK must be 6 bytes");

/* -------------------------------------------------------------------------
 * Application Callback Table for Vendor GATT Commands
 * ------------------------------------------------------------------------- */
typedef struct {
	void (*on_imu_stream_changed)(bool enabled);
	int (*on_set_profile)(uint8_t profile_id);
	int (*on_find_pen_ring)(uint8_t pattern_id, uint16_t duration_ms);
	int (*on_set_led_rgb)(uint8_t r, uint8_t g, uint8_t b);
	int (*on_set_findmy_key)(const uint8_t key[SPEN_CMD_FINDMY_KEY_LEN]);
	int (*on_set_fhn_eid)(const uint8_t eid[SPEN_CMD_FHN_EID_LEN], uint8_t flags);
	int (*on_set_fhn_utp)(bool utp_enabled);
	void (*on_system_reset)(void);
} gatt_vendor_cbs_t;

#ifdef __cplusplus
}
#endif

#endif /* SPEN_PHANTOM_GATT_H_ */
