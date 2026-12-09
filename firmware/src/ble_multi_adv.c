/*
 * S-Pen Phantom — Multi-Set BLE Advertising Manager (NCS v3.3+ / Zephyr 4.x)
 *
 * Interleaves 3 concurrent legacy-PDU advertising sets on nRF54L15 via
 * bt_le_ext_adv_create() (omitting BT_LE_ADV_OPT_EXT_ADV for BLE 4.x
 * smartphone compatibility):
 *   - Set 0 (BT_ID_DEFAULT): Connectable HOGP HID (0x1812) + Vendor GATT
 *   - Set 1 (id_findmy):     Non-connectable Apple Find My (28-byte P-224)
 *   - Set 2 (id_fhn):        Non-connectable Google Find Hub / FMDN (0xFEAA)
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ble_multi_adv.h"

#if defined(__has_include)
#if __has_include("spen_phantom_gatt.h")
#include "spen_phantom_gatt.h"
#endif
#endif

#include <errno.h>
#include <string.h>

#include <zephyr/bluetooth/addr.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gap.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/kernel.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/util.h>

/* NCS v3.2+ renamed BT_LE_ADV_OPT_CONNECTABLE -> BT_LE_ADV_OPT_CONN */
#ifndef BT_LE_ADV_OPT_CONN
#define BT_LE_ADV_OPT_CONN BT_LE_ADV_OPT_CONNECTABLE
#endif

/* Fallback Vendor GATT Service 128-bit UUID if spen_phantom_gatt.h is not yet present */
#ifndef SPEN_VENDOR_SVC_UUID_VAL
#define SPEN_VENDOR_SVC_UUID_VAL \
	BT_UUID_128_ENCODE(0x5350454e, 0x5048, 0x414e, 0x544f, 0x4d0000000001)
#endif

/* Compile-time demo keys MUST stay disabled by default so unprovisioned
 * devices never transmit invalid/static tracking beacons out of the box.
 */
#ifndef SPEN_ENABLE_DEMO_KEYS
#define SPEN_ENABLE_DEMO_KEYS 0
#endif

/* Appearance: HID Keyboard / Stylus (0x03C1) */
#define SPEN_GAP_APPEARANCE_LO        0xC1U
#define SPEN_GAP_APPEARANCE_HI        0x03U

/* Advertising intervals (in 0.625 ms units) */
#define HID_ADV_FAST_INT_MIN          BT_GAP_MS_TO_ADV_INTERVAL(100)
#define HID_ADV_FAST_INT_MAX          BT_GAP_MS_TO_ADV_INTERVAL(120)
#define HID_ADV_SLOW_INT_MIN          BT_GAP_MS_TO_ADV_INTERVAL(500)
#define HID_ADV_SLOW_INT_MAX          BT_GAP_MS_TO_ADV_INTERVAL(550)
#define HID_FAST_TO_SLOW_TIMEOUT_SEC  30

#define BEACON_ADV_INT_MIN            BT_GAP_MS_TO_ADV_INTERVAL(2000)
#define BEACON_ADV_INT_MAX            BT_GAP_MS_TO_ADV_INTERVAL(2050)

/* Apple Offline Finding Manufacturer Specific Data (29-byte payload -> 31-byte AD) */
#define APPLE_COMPANY_ID_LO           0x4CU
#define APPLE_COMPANY_ID_HI           0x00U
#define APPLE_OFFLINE_FINDING_TYPE    0x12U
#define APPLE_OFFLINE_FINDING_LEN     0x19U
#define APPLE_MFG_DATA_LEN            29U

/* Google Find Hub Network (FHN / FMDN) Service Data (24-byte payload -> 29-byte AD) */
#define FHN_SVC_UUID_LO               0xAAU
#define FHN_SVC_UUID_HI               0xFEU
#define FHN_SVC_DATA_LEN              24U

/* Zephyr settings keys */
#define SETTINGS_NS                   "spen"
#define SETTINGS_KEY_FINDMY           "spen/findmy_key"
#define SETTINGS_KEY_FHN              "spen/fhn_eid"

struct fhn_persisted_blob {
	uint8_t eid[BLE_MULTI_ADV_FHN_EID_LEN];
	uint8_t flags;
} __packed;

/* ---------------------------------------------------------------------------
 * Module State
 * ---------------------------------------------------------------------------
 */
static K_MUTEX_DEFINE(adv_mutex);

static bool initialized;
static bool running;

/* Set 0: Connectable HOGP + Vendor GATT */
static struct bt_le_ext_adv *adv_hid;
static bool hid_active;
static bool hid_fast_mode = true;
static struct k_work_delayable hid_slow_work;

/* Set 1: Apple Find My / OpenHaystack */
static struct bt_le_ext_adv *adv_findmy;
static uint8_t id_findmy = BT_ID_DEFAULT;
static bool id_findmy_created;
static bool findmy_provisioned;
static bool findmy_active;
static uint8_t findmy_key[BLE_MULTI_ADV_FINDMY_KEY_LEN];
static uint8_t findmy_status_byte;

/* Set 2: Google Find Hub / FMDN */
static struct bt_le_ext_adv *adv_fhn;
static uint8_t id_fhn = BT_ID_DEFAULT;
static bool id_fhn_created;
static bool fhn_provisioned;
static bool fhn_active;
static uint8_t fhn_eid[BLE_MULTI_ADV_FHN_EID_LEN];
static uint8_t fhn_hashed_flags;
static uint8_t fhn_frame_type = BLE_MULTI_ADV_FHN_FRAME_NORMAL;

#if SPEN_ENABLE_DEMO_KEYS
static const uint8_t demo_findmy_key[BLE_MULTI_ADV_FINDMY_KEY_LEN] = {
	0xD2, 0x50, 0x48, 0x41, 0x4E, 0x54, 0x4F, 0x4D,
	0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
	0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10,
	0x11, 0x12, 0x13, 0x14
};
static const uint8_t demo_fhn_eid[BLE_MULTI_ADV_FHN_EID_LEN] = {
	0x53, 0x50, 0x45, 0x4E, 0x46, 0x48, 0x4E, 0x01,
	0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09,
	0x0A, 0x0B, 0x0C, 0x0D
};
#endif

/* Set 0 Advertisement Data (29 bytes total, <= 31-byte legacy PDU limit):
 *   Flags (3 B) + Appearance 0x03C1 (4 B) + HID UUID 0x1812 (4 B) +
 *   Vendor 128-bit Service UUID (18 B) = 29 bytes.
 */
static const struct bt_data ad_hid[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA_BYTES(BT_DATA_GAP_APPEARANCE, SPEN_GAP_APPEARANCE_LO, SPEN_GAP_APPEARANCE_HI),
	BT_DATA_BYTES(BT_DATA_UUID16_ALL, BT_UUID_16_ENCODE(BT_UUID_HIDS_VAL)),
	BT_DATA_BYTES(BT_DATA_UUID128_ALL, SPEN_VENDOR_SVC_UUID_VAL),
};

/* Set 0 Scan Response Data: Complete Local Name */
static const struct bt_data sd_hid[] = {
	BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME, sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};

/* ---------------------------------------------------------------------------
 * Internal Helpers
 * ---------------------------------------------------------------------------
 */
static bool is_all_zero(const uint8_t *buf, size_t len)
{
	uint8_t acc = 0U;

	for (size_t i = 0; i < len; i++) {
		acc |= buf[i];
	}
	return (acc == 0U);
}

static void derive_findmy_addr(const uint8_t key[BLE_MULTI_ADV_FINDMY_KEY_LEN],
			       bt_addr_le_t *out_addr)
{
	out_addr->type = BT_ADDR_LE_RANDOM;
	/* BLE MAC is transmitted LSB-first; key[0] maps to MSB (addr.a.val[5]). */
	out_addr->a.val[5] = key[0] | 0xC0U;
	out_addr->a.val[4] = key[1];
	out_addr->a.val[3] = key[2];
	out_addr->a.val[2] = key[3];
	out_addr->a.val[1] = key[4];
	out_addr->a.val[0] = key[5];
}

/* ---------------------------------------------------------------------------
 * Zephyr Settings Handler (spen/findmy_key, spen/fhn_eid)
 * ---------------------------------------------------------------------------
 */
static int spen_settings_set(const char *name, size_t len,
			     settings_read_cb read_cb, void *cb_arg)
{
	const char *next;
	ssize_t rc;

	if (settings_name_steq(name, "findmy_key", &next) && !next) {
		if (len != BLE_MULTI_ADV_FINDMY_KEY_LEN) {
			return -EINVAL;
		}
		rc = read_cb(cb_arg, findmy_key, sizeof(findmy_key));
		if (rc < 0) {
			return (int)rc;
		}
		findmy_provisioned = !is_all_zero(findmy_key, sizeof(findmy_key));
		return 0;
	}

	if (settings_name_steq(name, "fhn_eid", &next) && !next) {
		struct fhn_persisted_blob blob;

		if (len != sizeof(blob)) {
			return -EINVAL;
		}
		rc = read_cb(cb_arg, &blob, sizeof(blob));
		if (rc < 0) {
			return (int)rc;
		}
		memcpy(fhn_eid, blob.eid, sizeof(fhn_eid));
		fhn_hashed_flags = blob.flags;
		fhn_provisioned = !is_all_zero(fhn_eid, sizeof(fhn_eid));
		return 0;
	}

	return -ENOENT;
}

SETTINGS_STATIC_HANDLER_DEFINE(spen, SETTINGS_NS, NULL, spen_settings_set, NULL, NULL);

/* ---------------------------------------------------------------------------
 * Set 0: Connectable HOGP + Vendor GATT
 * ---------------------------------------------------------------------------
 */
static void hid_adv_connected_cb(struct bt_le_ext_adv *adv,
				 struct bt_le_ext_adv_connected_info *info)
{
	ARG_UNUSED(adv);
	ARG_UNUSED(info);

	k_mutex_lock(&adv_mutex, K_FOREVER);
	hid_active = false;
	k_work_cancel_delayable(&hid_slow_work);
	k_mutex_unlock(&adv_mutex);
}

static const struct bt_le_ext_adv_cb hid_adv_cb = {
	.connected = hid_adv_connected_cb,
};

static int hid_set_create_or_update(bool fast)
{
	struct bt_le_adv_param param = {
		.id = BT_ID_DEFAULT,
		.sid = 0,
		.secondary_max_skip = 0,
		/* Legacy ADV_IND (no BT_LE_ADV_OPT_EXT_ADV) is connectable + scannable */
		.options = BT_LE_ADV_OPT_CONN,
		.interval_min = fast ? HID_ADV_FAST_INT_MIN : HID_ADV_SLOW_INT_MIN,
		.interval_max = fast ? HID_ADV_FAST_INT_MAX : HID_ADV_SLOW_INT_MAX,
		.peer = NULL,
	};
	int err;

	if (!adv_hid) {
		err = bt_le_ext_adv_create(&param, &hid_adv_cb, &adv_hid);
		if (err) {
			return err;
		}
	} else {
		err = bt_le_ext_adv_update_param(adv_hid, &param);
		if (err) {
			return err;
		}
	}

	return bt_le_ext_adv_set_data(adv_hid, ad_hid, ARRAY_SIZE(ad_hid),
				      sd_hid, ARRAY_SIZE(sd_hid));
}

static int hid_set_start_locked(void)
{
	int err;

	if (hid_active) {
		return 0;
	}

	err = hid_set_create_or_update(hid_fast_mode);
	if (err) {
		return err;
	}

	err = bt_le_ext_adv_start(adv_hid, BT_LE_EXT_ADV_START_DEFAULT);
	if (err) {
		return err;
	}

	hid_active = true;
	if (hid_fast_mode) {
		k_work_reschedule(&hid_slow_work, K_SECONDS(HID_FAST_TO_SLOW_TIMEOUT_SEC));
	}
	return 0;
}

static int hid_set_stop_locked(void)
{
	int err = 0;

	k_work_cancel_delayable(&hid_slow_work);
	if (adv_hid && hid_active) {
		err = bt_le_ext_adv_stop(adv_hid);
		if (err == 0 || err == -EALREADY) {
			hid_active = false;
			err = 0;
		}
	}
	return err;
}

static void hid_slow_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);

	k_mutex_lock(&adv_mutex, K_FOREVER);
	if (running && hid_active && hid_fast_mode) {
		hid_fast_mode = false;
		if (hid_set_stop_locked() == 0) {
			(void)hid_set_start_locked();
		}
	}
	k_mutex_unlock(&adv_mutex);
}

/* ---------------------------------------------------------------------------
 * Set 1: Apple Find My / OpenHaystack (28-byte P-224)
 * ---------------------------------------------------------------------------
 */
static int findmy_set_stop_locked(void)
{
	int err = 0;

	if (adv_findmy && findmy_active) {
		err = bt_le_ext_adv_stop(adv_findmy);
		if (err == 0 || err == -EALREADY) {
			findmy_active = false;
			err = 0;
		}
	}
	return err;
}

static int findmy_apply_and_start_locked(bool start_now)
{
	bt_addr_le_t static_addr;
	uint8_t mfg_payload[APPLE_MFG_DATA_LEN];
	int err;

	if (!findmy_provisioned) {
		return findmy_set_stop_locked();
	}

	err = findmy_set_stop_locked();
	if (err) {
		return err;
	}

	derive_findmy_addr(findmy_key, &static_addr);

	if (!id_findmy_created) {
		err = bt_id_create(&static_addr, NULL);
		if (err < 0) {
			return err;
		}
		id_findmy = (uint8_t)err;
		id_findmy_created = true;
	} else {
		err = bt_id_reset(id_findmy, &static_addr, NULL);
		if (err < 0) {
			return err;
		}
	}

	if (!adv_findmy) {
		struct bt_le_adv_param param = {
			.id = id_findmy,
			.sid = 1,
			.secondary_max_skip = 0,
			/* Non-connectable legacy PDU using key-derived static MAC */
			.options = BT_LE_ADV_OPT_USE_IDENTITY,
			.interval_min = BEACON_ADV_INT_MIN,
			.interval_max = BEACON_ADV_INT_MAX,
			.peer = NULL,
		};

		err = bt_le_ext_adv_create(&param, NULL, &adv_findmy);
		if (err) {
			return err;
		}
	}

	/* 29-byte Manufacturer Specific Data (+ 2-byte AD header = 31 bytes total):
	 *   [0..1]   0x4C, 0x00 (Apple Company ID)
	 *   [2]      0x12       (Offline Finding type)
	 *   [3]      0x19       (Offline Finding payload length = 25)
	 *   [4]      status     (battery/state byte)
	 *   [5..26]  key[6..27] (remaining 22 bytes of P-224 public key)
	 *   [27]     key[0]>>6  (2 MSBs of key[0] overwritten by 0xC0 in MAC)
	 *   [28]     0x00       (hint byte)
	 */
	mfg_payload[0] = APPLE_COMPANY_ID_LO;
	mfg_payload[1] = APPLE_COMPANY_ID_HI;
	mfg_payload[2] = APPLE_OFFLINE_FINDING_TYPE;
	mfg_payload[3] = APPLE_OFFLINE_FINDING_LEN;
	mfg_payload[4] = findmy_status_byte;
	memcpy(&mfg_payload[5], &findmy_key[6], 22U);
	mfg_payload[27] = (uint8_t)(findmy_key[0] >> 6);
	mfg_payload[28] = 0x00U;

	const struct bt_data ad_findmy[] = {
		BT_DATA(BT_DATA_MANUFACTURER_DATA, mfg_payload, sizeof(mfg_payload)),
	};

	err = bt_le_ext_adv_set_data(adv_findmy, ad_findmy, ARRAY_SIZE(ad_findmy), NULL, 0);
	if (err) {
		return err;
	}

	if (!start_now) {
		return 0;
	}

	err = bt_le_ext_adv_start(adv_findmy, BT_LE_EXT_ADV_START_DEFAULT);
	if (err == 0) {
		findmy_active = true;
	}
	return err;
}

/* ---------------------------------------------------------------------------
 * Set 2: Google Find Hub / FMDN (0xFEAA, 20-byte SECP160R1 EID)
 * ---------------------------------------------------------------------------
 */
static int fhn_set_stop_locked(void)
{
	int err = 0;

	if (adv_fhn && fhn_active) {
		err = bt_le_ext_adv_stop(adv_fhn);
		if (err == 0 || err == -EALREADY) {
			fhn_active = false;
			err = 0;
		}
	}
	return err;
}

static int fhn_apply_and_start_locked(bool start_now, bool rotate_mac)
{
	uint8_t svc_payload[FHN_SVC_DATA_LEN];
	int err;

	if (!fhn_provisioned) {
		return fhn_set_stop_locked();
	}

	err = fhn_set_stop_locked();
	if (err) {
		return err;
	}

	if (!id_fhn_created) {
		err = bt_id_create(NULL, NULL);
		if (err < 0) {
			return err;
		}
		id_fhn = (uint8_t)err;
		id_fhn_created = true;
	} else if (rotate_mac && (fhn_frame_type == BLE_MULTI_ADV_FHN_FRAME_NORMAL)) {
		/* Rotate random address in lockstep with EID (frozen in UTP 0x41 mode) */
		err = bt_id_reset(id_fhn, NULL, NULL);
		if (err < 0) {
			return err;
		}
	}

	if (!adv_fhn) {
		struct bt_le_adv_param param = {
			.id = id_fhn,
			.sid = 2,
			.secondary_max_skip = 0,
			/* Non-connectable legacy PDU on dedicated random identity */
			.options = BT_LE_ADV_OPT_USE_IDENTITY,
			.interval_min = BEACON_ADV_INT_MIN,
			.interval_max = BEACON_ADV_INT_MAX,
			.peer = NULL,
		};

		err = bt_le_ext_adv_create(&param, NULL, &adv_fhn);
		if (err) {
			return err;
		}
	}

	/* 24-byte Service Data (+ 3 B Flags + 2 B AD header = 29 bytes total):
	 *   [0..1]   0xAA, 0xFE  (16-bit Service UUID 0xFEAA, little-endian)
	 *   [2]      0x40 / 0x41 (FHN frame type: normal / UTP active)
	 *   [3..22]  eid[0..19]  (20-byte SECP160R1 EID)
	 *   [23]     flags       (1-byte Hashed Flags)
	 */
	svc_payload[0] = FHN_SVC_UUID_LO;
	svc_payload[1] = FHN_SVC_UUID_HI;
	svc_payload[2] = fhn_frame_type;
	memcpy(&svc_payload[3], fhn_eid, BLE_MULTI_ADV_FHN_EID_LEN);
	svc_payload[23] = fhn_hashed_flags;

	const struct bt_data ad_fhn[] = {
		BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
		BT_DATA(BT_DATA_SVC_DATA16, svc_payload, sizeof(svc_payload)),
	};

	err = bt_le_ext_adv_set_data(adv_fhn, ad_fhn, ARRAY_SIZE(ad_fhn), NULL, 0);
	if (err) {
		return err;
	}

	if (!start_now) {
		return 0;
	}

	err = bt_le_ext_adv_start(adv_fhn, BT_LE_EXT_ADV_START_DEFAULT);
	if (err == 0) {
		fhn_active = true;
	}
	return err;
}

/* ---------------------------------------------------------------------------
 * Public API
 * ---------------------------------------------------------------------------
 */
int ble_multi_adv_init(void)
{
	int err;

	k_mutex_lock(&adv_mutex, K_FOREVER);

	if (initialized) {
		k_mutex_unlock(&adv_mutex);
		return 0;
	}

	k_work_init_delayable(&hid_slow_work, hid_slow_work_handler);

#if SPEN_ENABLE_DEMO_KEYS
	if (!findmy_provisioned) {
		memcpy(findmy_key, demo_findmy_key, sizeof(findmy_key));
		findmy_provisioned = true;
	}
	if (!fhn_provisioned) {
		memcpy(fhn_eid, demo_fhn_eid, sizeof(fhn_eid));
		fhn_hashed_flags = 0x00U;
		fhn_provisioned = true;
	}
#endif

	err = hid_set_create_or_update(true);
	if (err) {
		k_mutex_unlock(&adv_mutex);
		return err;
	}

	if (findmy_provisioned) {
		err = findmy_apply_and_start_locked(false);
		if (err) {
			k_mutex_unlock(&adv_mutex);
			return err;
		}
	}

	if (fhn_provisioned) {
		err = fhn_apply_and_start_locked(false, false);
		if (err) {
			k_mutex_unlock(&adv_mutex);
			return err;
		}
	}

	initialized = true;
	k_mutex_unlock(&adv_mutex);
	return 0;
}

int ble_multi_adv_set_findmy_key(const uint8_t key[BLE_MULTI_ADV_FINDMY_KEY_LEN])
{
	int err;

	if (!key) {
		return -EINVAL;
	}

	k_mutex_lock(&adv_mutex, K_FOREVER);

	if (is_all_zero(key, BLE_MULTI_ADV_FINDMY_KEY_LEN)) {
		memset(findmy_key, 0, sizeof(findmy_key));
		findmy_provisioned = false;
		(void)settings_delete(SETTINGS_KEY_FINDMY);
		err = findmy_set_stop_locked();
		k_mutex_unlock(&adv_mutex);
		return err;
	}

	memcpy(findmy_key, key, sizeof(findmy_key));
	findmy_provisioned = true;

	err = settings_save_one(SETTINGS_KEY_FINDMY, findmy_key, sizeof(findmy_key));
	if (err) {
		k_mutex_unlock(&adv_mutex);
		return err;
	}

	if (initialized) {
		err = findmy_apply_and_start_locked(running);
	}

	k_mutex_unlock(&adv_mutex);
	return err;
}

int ble_multi_adv_set_fhn_eid(const uint8_t eid[BLE_MULTI_ADV_FHN_EID_LEN], uint8_t flags)
{
	struct fhn_persisted_blob blob;
	int err;

	if (!eid) {
		return -EINVAL;
	}

	k_mutex_lock(&adv_mutex, K_FOREVER);

	if (is_all_zero(eid, BLE_MULTI_ADV_FHN_EID_LEN)) {
		memset(fhn_eid, 0, sizeof(fhn_eid));
		fhn_hashed_flags = 0U;
		fhn_provisioned = false;
		(void)settings_delete(SETTINGS_KEY_FHN);
		err = fhn_set_stop_locked();
		k_mutex_unlock(&adv_mutex);
		return err;
	}

	memcpy(fhn_eid, eid, sizeof(fhn_eid));
	fhn_hashed_flags = flags;
	fhn_provisioned = true;

	memcpy(blob.eid, fhn_eid, sizeof(blob.eid));
	blob.flags = fhn_hashed_flags;

	err = settings_save_one(SETTINGS_KEY_FHN, &blob, sizeof(blob));
	if (err) {
		k_mutex_unlock(&adv_mutex);
		return err;
	}

	if (initialized) {
		err = fhn_apply_and_start_locked(running, true);
	}

	k_mutex_unlock(&adv_mutex);
	return err;
}

int ble_multi_adv_set_findmy_status(uint8_t status_byte)
{
	int err = 0;

	k_mutex_lock(&adv_mutex, K_FOREVER);
	findmy_status_byte = status_byte;
	if (initialized && findmy_provisioned) {
		err = findmy_apply_and_start_locked(running);
	}
	k_mutex_unlock(&adv_mutex);
	return err;
}

int ble_multi_adv_set_fhn_utp_mode(bool utp_active)
{
	int err = 0;

	k_mutex_lock(&adv_mutex, K_FOREVER);
	fhn_frame_type = utp_active ? BLE_MULTI_ADV_FHN_FRAME_UTP : BLE_MULTI_ADV_FHN_FRAME_NORMAL;
	if (initialized && fhn_provisioned) {
		err = fhn_apply_and_start_locked(running, false);
	}
	k_mutex_unlock(&adv_mutex);
	return err;
}

int ble_multi_adv_set_hid_fast_mode(bool fast)
{
	int err = 0;

	k_mutex_lock(&adv_mutex, K_FOREVER);
	hid_fast_mode = fast;
	if (initialized && hid_active) {
		err = hid_set_stop_locked();
		if (err == 0) {
			err = hid_set_start_locked();
		}
	}
	k_mutex_unlock(&adv_mutex);
	return err;
}

uint8_t ble_multi_adv_get_beacon_mask(void)
{
	uint8_t mask = 0U;

	k_mutex_lock(&adv_mutex, K_FOREVER);
	if (hid_active) {
		mask |= BLE_MULTI_ADV_MASK_HID;
	}
	if (findmy_active) {
		mask |= BLE_MULTI_ADV_MASK_FINDMY;
	}
	if (fhn_active) {
		mask |= BLE_MULTI_ADV_MASK_FHN;
	}
	k_mutex_unlock(&adv_mutex);

	return mask;
}

int ble_multi_adv_start_all(void)
{
	int err;

	k_mutex_lock(&adv_mutex, K_FOREVER);

	if (!initialized) {
		k_mutex_unlock(&adv_mutex);
		return -EAGAIN;
	}

	running = true;

	err = hid_set_start_locked();
	if (err) {
		k_mutex_unlock(&adv_mutex);
		return err;
	}

	if (findmy_provisioned && !findmy_active) {
		err = findmy_apply_and_start_locked(true);
		if (err) {
			k_mutex_unlock(&adv_mutex);
			return err;
		}
	}

	if (fhn_provisioned && !fhn_active) {
		err = fhn_apply_and_start_locked(true, false);
		if (err) {
			k_mutex_unlock(&adv_mutex);
			return err;
		}
	}

	k_mutex_unlock(&adv_mutex);
	return 0;
}

int ble_multi_adv_stop_all(void)
{
	int err_hid, err_fm, err_fhn;

	k_mutex_lock(&adv_mutex, K_FOREVER);

	running = false;
	err_hid = hid_set_stop_locked();
	err_fm  = findmy_set_stop_locked();
	err_fhn = fhn_set_stop_locked();

	k_mutex_unlock(&adv_mutex);

	if (err_hid) {
		return err_hid;
	}
	if (err_fm) {
		return err_fm;
	}
	return err_fhn;
}
