/*
 * S-Pen Phantom — 3-Report Composite BLE HOGP HID Air Actions Service
 * Service UUID: 0x1812 (HID over GATT)
 *   Report ID 1: Keyboard (8 bytes: mod, res, 6 keys)
 *   Report ID 2: Consumer Control (2 bytes: 16-bit Consumer Usage LE)
 *   Report ID 3: Mouse (4 bytes: buttons, dx, dy, wheel)
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "hid_air_actions.h"
#include "spen_phantom_gatt.h"

#include <errno.h>
#include <string.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>

LOG_MODULE_REGISTER(spen_hogp, LOG_LEVEL_INF);

/* Standard HID Usage IDs (Keyboard) */
#define HID_KEY_NONE        0x00U
#define HID_KEY_C           0x06U
#define HID_KEY_E           0x08U
#define HID_KEY_P           0x13U
#define HID_KEY_Z           0x1DU
#define HID_KEY_ENTER       0x28U
#define HID_KEY_ESC         0x29U
#define HID_KEY_SPACE       0x2CU
#define HID_KEY_RIGHT       0x4FU
#define HID_KEY_LEFT        0x50U
#define HID_KEY_DOWN        0x51U
#define HID_KEY_UP          0x52U

#define HID_MOD_LCTRL       0x01U
#define HID_MOD_LSHIFT      0x02U

/* Standard Consumer Control Usages (16-bit) */
#define HID_CC_PLAY_PAUSE   0x00CDU
#define HID_CC_NEXT_TRACK   0x00B5U
#define HID_CC_PREV_TRACK   0x00B6U
#define HID_CC_VOL_UP       0x00E9U
#define HID_CC_VOL_DOWN     0x00EAU
#define HID_CC_MUTE         0x00E2U
#define HID_CC_CAMERA_SNAP  0x00E9U /* Android camera shutter listens to Volume Up */

/* HID Information: bcdHID=1.11 (0x0111), bCountryCode=0, Flags=RemoteWake|NormallyConnectable */
static const uint8_t hid_info_val[4] = { 0x11U, 0x01U, 0x00U, 0x03U };
static uint8_t hid_protocol_mode = 0x01U; /* Report Protocol */

/* Report Reference descriptors: { Report ID, Report Type (1=Input) } */
static const uint8_t ref_kbd_in[2]   = { 0x01U, 0x01U };
static const uint8_t ref_cc_in[2]    = { 0x02U, 0x01U };
static const uint8_t ref_mouse_in[2] = { 0x03U, 0x01U };

/* Composite 3-Report HID Report Map (ID 1 Keyboard, ID 2 Consumer, ID 3 Mouse) */
static const uint8_t hid_report_map[] = {
	/* Report ID 1: Keyboard (8 bytes) */
	0x05, 0x01,       /* Usage Page (Generic Desktop) */
	0x09, 0x06,       /* Usage (Keyboard) */
	0xA1, 0x01,       /* Collection (Application) */
	0x85, 0x01,       /*   Report ID (1) */
	0x05, 0x07,       /*   Usage Page (Key Codes) */
	0x19, 0xE0,       /*   Usage Minimum (224) */
	0x29, 0xE7,       /*   Usage Maximum (231) */
	0x15, 0x00,       /*   Logical Minimum (0) */
	0x25, 0x01,       /*   Logical Maximum (1) */
	0x75, 0x01,       /*   Report Size (1) */
	0x95, 0x08,       /*   Report Count (8) */
	0x81, 0x02,       /*   Input (Data, Variable, Absolute) */
	0x95, 0x01,       /*   Report Count (1) */
	0x75, 0x08,       /*   Report Size (8) */
	0x81, 0x01,       /*   Input (Constant) */
	0x95, 0x06,       /*   Report Count (6) */
	0x75, 0x08,       /*   Report Size (8) */
	0x15, 0x00,       /*   Logical Minimum (0) */
	0x25, 0x65,       /*   Logical Maximum (101) */
	0x05, 0x07,       /*   Usage Page (Key Codes) */
	0x19, 0x00,       /*   Usage Minimum (0) */
	0x29, 0x65,       /*   Usage Maximum (101) */
	0x81, 0x00,       /*   Input (Data, Array) */
	0xC0,             /* End Collection */

	/* Report ID 2: Consumer Control (2 bytes, 16-bit usage) */
	0x05, 0x0C,       /* Usage Page (Consumer) */
	0x09, 0x01,       /* Usage (Consumer Control) */
	0xA1, 0x01,       /* Collection (Application) */
	0x85, 0x02,       /*   Report ID (2) */
	0x15, 0x00,       /*   Logical Minimum (0) */
	0x26, 0xFF, 0x03, /*   Logical Maximum (1023) */
	0x19, 0x00,       /*   Usage Minimum (0) */
	0x2A, 0xFF, 0x03, /*   Usage Maximum (1023) */
	0x75, 0x10,       /*   Report Size (16) */
	0x95, 0x01,       /*   Report Count (1) */
	0x81, 0x00,       /*   Input (Data, Array) */
	0xC0,             /* End Collection */

	/* Report ID 3: Mouse (4 bytes: buttons, dx, dy, wheel) */
	0x05, 0x01,       /* Usage Page (Generic Desktop) */
	0x09, 0x02,       /* Usage (Mouse) */
	0xA1, 0x01,       /* Collection (Application) */
	0x85, 0x03,       /*   Report ID (3) */
	0x09, 0x01,       /*   Usage (Pointer) */
	0xA1, 0x00,       /*   Collection (Physical) */
	0x05, 0x09,       /*     Usage Page (Buttons) */
	0x19, 0x01,       /*     Usage Minimum (1) */
	0x29, 0x03,       /*     Usage Maximum (3) */
	0x15, 0x00,       /*     Logical Minimum (0) */
	0x25, 0x01,       /*     Logical Maximum (1) */
	0x95, 0x03,       /*     Report Count (3) */
	0x75, 0x01,       /*     Report Size (1) */
	0x81, 0x02,       /*     Input (Data, Variable, Absolute) */
	0x95, 0x01,       /*     Report Count (1) */
	0x75, 0x05,       /*     Report Size (5) */
	0x81, 0x01,       /*     Input (Constant) */
	0x05, 0x01,       /*     Usage Page (Generic Desktop) */
	0x09, 0x30,       /*     Usage (X) */
	0x09, 0x31,       /*     Usage (Y) */
	0x09, 0x38,       /*     Usage (Wheel) */
	0x15, 0x81,       /*     Logical Minimum (-127) */
	0x25, 0x7F,       /*     Logical Maximum (127) */
	0x75, 0x08,       /*     Report Size (8) */
	0x95, 0x03,       /*     Report Count (3) */
	0x81, 0x06,       /*     Input (Data, Variable, Relative) */
	0xC0,             /*   End Collection */
	0xC0              /* End Collection */
};

static uint8_t kbd_report_buf[8];
static uint8_t cc_report_buf[2];
static uint8_t mouse_report_buf[4];

static bool kbd_notify_en;
static bool cc_notify_en;
static bool mouse_notify_en;
static uint8_t active_profile = SPEN_PROFILE_UNIVERSAL_MEDIA;
static struct bt_conn *active_conn;

static ssize_t read_static_buf(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			       void *buf, uint16_t len, uint16_t offset,
			       const void *src, uint16_t src_len)
{
	return bt_gatt_attr_read(conn, attr, buf, len, offset, src, src_len);
}

static ssize_t read_hid_info(struct bt_conn *c, const struct bt_gatt_attr *a,
			     void *b, uint16_t l, uint16_t o)
{
	return read_static_buf(c, a, b, l, o, hid_info_val, sizeof(hid_info_val));
}

static ssize_t read_report_map(struct bt_conn *c, const struct bt_gatt_attr *a,
			       void *b, uint16_t l, uint16_t o)
{
	return read_static_buf(c, a, b, l, o, hid_report_map, sizeof(hid_report_map));
}

static ssize_t read_proto_mode(struct bt_conn *c, const struct bt_gatt_attr *a,
			       void *b, uint16_t l, uint16_t o)
{
	return read_static_buf(c, a, b, l, o, &hid_protocol_mode, sizeof(hid_protocol_mode));
}

static ssize_t write_proto_mode(struct bt_conn *c, const struct bt_gatt_attr *a,
				const void *b, uint16_t l, uint16_t o, uint8_t f)
{
	ARG_UNUSED(c); ARG_UNUSED(a); ARG_UNUSED(o); ARG_UNUSED(f);
	if (l != 1U) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}
	hid_protocol_mode = ((const uint8_t *)b)[0];
	return l;
}

static ssize_t write_ctrl_point(struct bt_conn *c, const struct bt_gatt_attr *a,
				const void *b, uint16_t l, uint16_t o, uint8_t f)
{
	ARG_UNUSED(c); ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(o); ARG_UNUSED(f);
	return l;
}

static ssize_t read_kbd_report(struct bt_conn *c, const struct bt_gatt_attr *a,
			       void *b, uint16_t l, uint16_t o)
{
	return read_static_buf(c, a, b, l, o, kbd_report_buf, sizeof(kbd_report_buf));
}

static ssize_t read_cc_report(struct bt_conn *c, const struct bt_gatt_attr *a,
			      void *b, uint16_t l, uint16_t o)
{
	return read_static_buf(c, a, b, l, o, cc_report_buf, sizeof(cc_report_buf));
}

static ssize_t read_mouse_report(struct bt_conn *c, const struct bt_gatt_attr *a,
				 void *b, uint16_t l, uint16_t o)
{
	return read_static_buf(c, a, b, l, o, mouse_report_buf, sizeof(mouse_report_buf));
}

static ssize_t read_ref_kbd(struct bt_conn *c, const struct bt_gatt_attr *a,
			    void *b, uint16_t l, uint16_t o)
{
	return read_static_buf(c, a, b, l, o, ref_kbd_in, sizeof(ref_kbd_in));
}

static ssize_t read_ref_cc(struct bt_conn *c, const struct bt_gatt_attr *a,
			   void *b, uint16_t l, uint16_t o)
{
	return read_static_buf(c, a, b, l, o, ref_cc_in, sizeof(ref_cc_in));
}

static ssize_t read_ref_mouse(struct bt_conn *c, const struct bt_gatt_attr *a,
			      void *b, uint16_t l, uint16_t o)
{
	return read_static_buf(c, a, b, l, o, ref_mouse_in, sizeof(ref_mouse_in));
}

static void kbd_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	ARG_UNUSED(attr);
	kbd_notify_en = (value == BT_GATT_CCC_NOTIFY);
}

static void cc_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	ARG_UNUSED(attr);
	cc_notify_en = (value == BT_GATT_CCC_NOTIFY);
}

static void mouse_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	ARG_UNUSED(attr);
	mouse_notify_en = (value == BT_GATT_CCC_NOTIFY);
}

BT_GATT_SERVICE_DEFINE(hogp_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_HIDS),
	BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_INFO, BT_GATT_CHRC_READ,
			       BT_GATT_PERM_READ_ENCRYPT, read_hid_info, NULL, NULL),
	BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT_MAP, BT_GATT_CHRC_READ,
			       BT_GATT_PERM_READ_ENCRYPT, read_report_map, NULL, NULL),
	BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_PROTOCOL_MODE,
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE_WITHOUT_RESP,
			       BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT,
			       read_proto_mode, write_proto_mode, NULL),
	BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_CTRL_POINT, BT_GATT_CHRC_WRITE_WITHOUT_RESP,
			       BT_GATT_PERM_WRITE_ENCRYPT, NULL, write_ctrl_point, NULL),

	/* Report ID 1: Keyboard Input (attr index 10) */
	BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT, BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_READ_ENCRYPT, read_kbd_report, NULL, NULL),
	BT_GATT_CCC(kbd_ccc_changed, BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT),
	BT_GATT_DESCRIPTOR(BT_UUID_HIDS_REPORT_REF, BT_GATT_PERM_READ_ENCRYPT,
			   read_ref_kbd, NULL, NULL),

	/* Report ID 2: Consumer Control Input (attr index 14) */
	BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT, BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_READ_ENCRYPT, read_cc_report, NULL, NULL),
	BT_GATT_CCC(cc_ccc_changed, BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT),
	BT_GATT_DESCRIPTOR(BT_UUID_HIDS_REPORT_REF, BT_GATT_PERM_READ_ENCRYPT,
			   read_ref_cc, NULL, NULL),

	/* Report ID 3: Mouse Input (attr index 18) */
	BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT, BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_READ_ENCRYPT, read_mouse_report, NULL, NULL),
	BT_GATT_CCC(mouse_ccc_changed, BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT),
	BT_GATT_DESCRIPTOR(BT_UUID_HIDS_REPORT_REF, BT_GATT_PERM_READ_ENCRYPT,
			   read_ref_mouse, NULL, NULL)
);

static void on_connected(struct bt_conn *conn, uint8_t err)
{
	if (err == 0U) {
		active_conn = bt_conn_ref(conn);
	}
}

static void on_disconnected(struct bt_conn *conn, uint8_t reason)
{
	ARG_UNUSED(reason);
	if (active_conn == conn) {
		bt_conn_unref(active_conn);
		active_conn = NULL;
	}
	kbd_notify_en = false;
	cc_notify_en = false;
	mouse_notify_en = false;
}

BT_CONN_CB_DEFINE(hogp_conn_cbs) = {
	.connected = on_connected,
	.disconnected = on_disconnected,
};

static int send_kbd_tap(uint8_t mod, uint8_t keycode)
{
	if ((active_conn == NULL) || !kbd_notify_en) {
		return -ENOTCONN;
	}
	memset(kbd_report_buf, 0, sizeof(kbd_report_buf));
	kbd_report_buf[0] = mod;
	kbd_report_buf[2] = keycode;
	int err = bt_gatt_notify(active_conn, &hogp_svc.attrs[10],
				 kbd_report_buf, sizeof(kbd_report_buf));
	if (err != 0) {
		return err;
	}
	k_msleep(12);
	memset(kbd_report_buf, 0, sizeof(kbd_report_buf));
	return bt_gatt_notify(active_conn, &hogp_svc.attrs[10],
			      kbd_report_buf, sizeof(kbd_report_buf));
}

static int send_cc_tap(uint16_t usage)
{
	if ((active_conn == NULL) || !cc_notify_en) {
		return -ENOTCONN;
	}
	sys_put_le16(usage, cc_report_buf);
	int err = bt_gatt_notify(active_conn, &hogp_svc.attrs[14],
				 cc_report_buf, sizeof(cc_report_buf));
	if (err != 0) {
		return err;
	}
	k_msleep(12);
	memset(cc_report_buf, 0, sizeof(cc_report_buf));
	return bt_gatt_notify(active_conn, &hogp_svc.attrs[14],
			      cc_report_buf, sizeof(cc_report_buf));
}

static int send_mouse_wheel(int8_t wheel_delta)
{
	if ((active_conn == NULL) || !mouse_notify_en) {
		return -ENOTCONN;
	}
	mouse_report_buf[0] = 0U;
	mouse_report_buf[1] = 0U;
	mouse_report_buf[2] = 0U;
	mouse_report_buf[3] = (uint8_t)wheel_delta;
	return bt_gatt_notify(active_conn, &hogp_svc.attrs[18],
			      mouse_report_buf, sizeof(mouse_report_buf));
}

int hid_air_actions_init(void)
{
	active_profile = SPEN_PROFILE_UNIVERSAL_MEDIA;
	return 0;
}

int hid_air_actions_set_profile(uint8_t profile_id)
{
	if (profile_id >= SPEN_PROFILE_COUNT) {
		return -EINVAL;
	}
	active_profile = profile_id;
	return 0;
}

uint8_t hid_air_actions_get_profile(void)
{
	return active_profile;
}

int hid_air_actions_send_gesture(uint8_t gesture_code)
{
	if (active_conn == NULL) {
		return -ENOTCONN;
	}

	switch (active_profile) {
	case SPEN_PROFILE_SAMSUNG_NOTES:
		switch (gesture_code) {
		case SPEN_GESTURE_FLICK_LEFT:   return send_kbd_tap(HID_MOD_LCTRL, HID_KEY_Z);
		case SPEN_GESTURE_FLICK_RIGHT:  return send_kbd_tap(HID_MOD_LCTRL | HID_MOD_LSHIFT, HID_KEY_Z);
		case SPEN_GESTURE_FLICK_UP:     return send_mouse_wheel(3);
		case SPEN_GESTURE_FLICK_DOWN:   return send_mouse_wheel(-3);
		case SPEN_GESTURE_SINGLE_CLICK: return send_kbd_tap(0U, HID_KEY_P);
		case SPEN_GESTURE_DOUBLE_CLICK: return send_kbd_tap(0U, HID_KEY_E);
		default: return 0;
		}

	case SPEN_PROFILE_CAMERA:
		switch (gesture_code) {
		case SPEN_GESTURE_SINGLE_CLICK: return send_cc_tap(HID_CC_CAMERA_SNAP);
		case SPEN_GESTURE_DOUBLE_CLICK: return send_kbd_tap(0U, HID_KEY_C);
		case SPEN_GESTURE_CIRCLE_CW:    return send_cc_tap(HID_CC_VOL_UP);
		case SPEN_GESTURE_CIRCLE_CCW:   return send_cc_tap(HID_CC_VOL_DOWN);
		default: return 0;
		}

	case SPEN_PROFILE_PRESENTATION:
		switch (gesture_code) {
		case SPEN_GESTURE_FLICK_RIGHT:
		case SPEN_GESTURE_SINGLE_CLICK: return send_kbd_tap(0U, HID_KEY_RIGHT);
		case SPEN_GESTURE_FLICK_LEFT:
		case SPEN_GESTURE_DOUBLE_CLICK: return send_kbd_tap(0U, HID_KEY_LEFT);
		case SPEN_GESTURE_LONG_PRESS:   return send_kbd_tap(0U, HID_KEY_ESC);
		default: return 0;
		}

	case SPEN_PROFILE_UNIVERSAL_MEDIA:
	default:
		switch (gesture_code) {
		case SPEN_GESTURE_SINGLE_CLICK: return send_cc_tap(HID_CC_PLAY_PAUSE);
		case SPEN_GESTURE_DOUBLE_CLICK:
		case SPEN_GESTURE_FLICK_RIGHT:  return send_cc_tap(HID_CC_NEXT_TRACK);
		case SPEN_GESTURE_FLICK_LEFT:   return send_cc_tap(HID_CC_PREV_TRACK);
		case SPEN_GESTURE_FLICK_UP:
		case SPEN_GESTURE_CIRCLE_CW:    return send_cc_tap(HID_CC_VOL_UP);
		case SPEN_GESTURE_FLICK_DOWN:
		case SPEN_GESTURE_CIRCLE_CCW:   return send_cc_tap(HID_CC_VOL_DOWN);
		case SPEN_GESTURE_LONG_PRESS:   return send_cc_tap(HID_CC_MUTE);
		default: return 0;
		}
	}
}
