/*
 * S-Pen Phantom — Canonical Vendor GATT Service Implementation
 * UUID base: 5048000x-5350-454e-a170-7068616e746f
 *   EVENT_TX    (0002): 8-byte Notify
 *   IMU_STREAM  (0003): 20-byte Notify
 *   STATUS      (0004): 16-byte Read / Notify
 *   CONTROL_RX  (0005): 2..29-byte Write / Write-No-Resp (commands 0x01..0x08)
 *   CONTROL_ACK (0006): 6-byte Notify
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "gatt_vendor.h"
#include "ble_multi_adv.h"
#include "buzzer_led.h"
#include "hid_air_actions.h"

#include <errno.h>
#include <math.h>
#include <string.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/reboot.h>

LOG_MODULE_REGISTER(spen_gatt, LOG_LEVEL_INF);

static const struct bt_uuid_128 uuid_svc =
	BT_UUID_INIT_128(SPEN_PHANTOM_SVC_UUID_VAL);
static const struct bt_uuid_128 uuid_event_tx =
	BT_UUID_INIT_128(SPEN_PHANTOM_EVENT_TX_UUID_VAL);
static const struct bt_uuid_128 uuid_imu_stream =
	BT_UUID_INIT_128(SPEN_PHANTOM_IMU_STREAM_UUID_VAL);
static const struct bt_uuid_128 uuid_status =
	BT_UUID_INIT_128(SPEN_PHANTOM_STATUS_UUID_VAL);
static const struct bt_uuid_128 uuid_control_rx =
	BT_UUID_INIT_128(SPEN_PHANTOM_CONTROL_RX_UUID_VAL);
static const struct bt_uuid_128 uuid_control_ack =
	BT_UUID_INIT_128(SPEN_PHANTOM_CONTROL_ACK_UUID_VAL);

static struct bt_conn *g_conn;
static bool g_event_tx_en;
static bool g_imu_stream_en;
static bool g_status_notify_en;
static bool g_ack_notify_en;
static uint16_t g_ack_seq;

static spen_status_pkt_t g_status_pkt;
static gatt_vendor_cbs_t g_cbs;

static int16_t clamp_i16(float val)
{
	if (!isfinite(val)) {
		return 0;
	}
	if (val > 32767.0f) {
		return 32767;
	}
	if (val < -32768.0f) {
		return -32768;
	}
	return (int16_t)lroundf(val);
}

static void event_tx_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	ARG_UNUSED(attr);
	g_event_tx_en = (value == BT_GATT_CCC_NOTIFY);
}

static void imu_stream_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	ARG_UNUSED(attr);
	bool enabled = (value == BT_GATT_CCC_NOTIFY);
	g_imu_stream_en = enabled;
	if (g_cbs.on_imu_stream_changed != NULL) {
		g_cbs.on_imu_stream_changed(enabled);
	}
}

static void status_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	ARG_UNUSED(attr);
	g_status_notify_en = (value == BT_GATT_CCC_NOTIFY);
}

static void ack_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	ARG_UNUSED(attr);
	g_ack_notify_en = (value == BT_GATT_CCC_NOTIFY);
}

static ssize_t read_status(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			   void *buf, uint16_t len, uint16_t offset)
{
	g_status_pkt.uptime_s = sys_cpu_to_le32((uint32_t)(k_uptime_get() / 1000LL));
	g_status_pkt.active_profile = hid_air_actions_get_profile();
	g_status_pkt.beacon_mask = ble_multi_adv_get_beacon_mask();
	return bt_gatt_attr_read(conn, attr, buf, len, offset,
				 &g_status_pkt, sizeof(g_status_pkt));
}

static ssize_t write_control_rx(struct bt_conn *conn, const struct bt_gatt_attr *attr,
				const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(attr);
	ARG_UNUSED(flags);

	if ((offset != 0U) || (len < 2U)) {
		(void)gatt_vendor_notify_ack(0U, SPEN_ACK_EINVAL, len);
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}

	const uint8_t *data = (const uint8_t *)buf;
	uint8_t cmd = data[0];
	uint8_t ack_status = SPEN_ACK_OK;
	uint16_t detail = 0U;
	int err = 0;

	switch (cmd) {
	case SPEN_CMD_SET_PROFILE:
		if (len != 2U) {
			ack_status = SPEN_ACK_EINVAL;
			break;
		}
		err = (g_cbs.on_set_profile != NULL)
			? g_cbs.on_set_profile(data[1])
			: hid_air_actions_set_profile(data[1]);
		if (err != 0) {
			ack_status = SPEN_ACK_EINVAL;
		}
		detail = data[1];
		break;

	case SPEN_CMD_FIND_PEN_RING:
		if (len != 4U) {
			ack_status = SPEN_ACK_EINVAL;
			break;
		}
		{
			uint8_t pattern = data[1];
			uint16_t dur_ms = sys_get_le16(&data[2]);
			err = (g_cbs.on_find_pen_ring != NULL)
				? g_cbs.on_find_pen_ring(pattern, dur_ms)
				: buzzer_led_find_pen_ring(pattern, dur_ms);
			if (err == -EPERM) {
				ack_status = SPEN_ACK_BROWNOUT;
			} else if (err != 0) {
				ack_status = SPEN_ACK_EIO;
			}
			detail = dur_ms;
		}
		break;

	case SPEN_CMD_SET_IMU_STREAM:
		if (len != 2U) {
			ack_status = SPEN_ACK_EINVAL;
			break;
		}
		g_imu_stream_en = (data[1] != 0U);
		if (g_cbs.on_imu_stream_changed != NULL) {
			g_cbs.on_imu_stream_changed(g_imu_stream_en);
		}
		detail = g_imu_stream_en ? 1U : 0U;
		break;

	case SPEN_CMD_SET_LED_RGB:
		if (len != 4U) {
			ack_status = SPEN_ACK_EINVAL;
			break;
		}
		err = (g_cbs.on_set_led_rgb != NULL)
			? g_cbs.on_set_led_rgb(data[1], data[2], data[3])
			: buzzer_led_set_rgb(data[1], data[2], data[3]);
		if (err != 0) {
			ack_status = SPEN_ACK_EIO;
		}
		break;

	case SPEN_CMD_SET_FINDMY_KEY:
		if (len != (1U + SPEN_CMD_FINDMY_KEY_LEN)) {
			ack_status = SPEN_ACK_EINVAL;
			break;
		}
		err = (g_cbs.on_set_findmy_key != NULL)
			? g_cbs.on_set_findmy_key(&data[1])
			: ble_multi_adv_set_findmy_key(&data[1]);
		if (err != 0) {
			ack_status = SPEN_ACK_EIO;
		}
		detail = ble_multi_adv_get_beacon_mask();
		break;

	case SPEN_CMD_SET_FHN_EID:
		if (len != (1U + SPEN_CMD_FHN_EID_LEN + 1U)) {
			ack_status = SPEN_ACK_EINVAL;
			break;
		}
		err = (g_cbs.on_set_fhn_eid != NULL)
			? g_cbs.on_set_fhn_eid(&data[1], data[1U + SPEN_CMD_FHN_EID_LEN])
			: ble_multi_adv_set_fhn_eid(&data[1], data[1U + SPEN_CMD_FHN_EID_LEN]);
		if (err != 0) {
			ack_status = SPEN_ACK_EIO;
		}
		detail = ble_multi_adv_get_beacon_mask();
		break;

	case SPEN_CMD_SET_FHN_UTP:
		if (len != 2U) {
			ack_status = SPEN_ACK_EINVAL;
			break;
		}
		err = (g_cbs.on_set_fhn_utp != NULL)
			? g_cbs.on_set_fhn_utp(data[1] != 0U)
			: ble_multi_adv_set_fhn_utp_mode(data[1] != 0U);
		if (err != 0) {
			ack_status = SPEN_ACK_EIO;
		}
		detail = data[1];
		break;

	case SPEN_CMD_SYSTEM_RESET:
		if ((len != 2U) || (data[1] != SPEN_CMD_RESET_MAGIC)) {
			ack_status = SPEN_ACK_EINVAL;
			break;
		}
		(void)gatt_vendor_notify_ack(cmd, SPEN_ACK_OK, 0U);
		k_msleep(50);
		if (g_cbs.on_system_reset != NULL) {
			g_cbs.on_system_reset();
		} else {
			sys_reboot(SYS_REBOOT_COLD);
		}
		return len;

	default:
		ack_status = SPEN_ACK_ENOTSUP;
		break;
	}

	(void)gatt_vendor_notify_ack(cmd, ack_status, detail);
	return len;
}

BT_GATT_SERVICE_DEFINE(spen_vendor_svc,
	BT_GATT_PRIMARY_SERVICE(&uuid_svc),

	/* attr[2]: EVENT_TX (8 B Notify) */
	BT_GATT_CHARACTERISTIC(&uuid_event_tx.uuid, BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_NONE, NULL, NULL, NULL),
	BT_GATT_CCC(event_tx_ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),

	/* attr[5]: IMU_STREAM (20 B Notify) */
	BT_GATT_CHARACTERISTIC(&uuid_imu_stream.uuid, BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_NONE, NULL, NULL, NULL),
	BT_GATT_CCC(imu_stream_ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),

	/* attr[8]: STATUS (16 B Read + Notify) */
	BT_GATT_CHARACTERISTIC(&uuid_status.uuid, BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_READ, read_status, NULL, NULL),
	BT_GATT_CCC(status_ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),

	/* attr[11]: CONTROL_RX (Write + Write-No-Resp) */
	BT_GATT_CHARACTERISTIC(&uuid_control_rx.uuid,
			       BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP,
			       BT_GATT_PERM_WRITE, NULL, write_control_rx, NULL),

	/* attr[13]: CONTROL_ACK (6 B Notify) */
	BT_GATT_CHARACTERISTIC(&uuid_control_ack.uuid, BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_NONE, NULL, NULL, NULL),
	BT_GATT_CCC(ack_ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE)
);

static void on_connected(struct bt_conn *conn, uint8_t err)
{
	if (err == 0U) {
		g_conn = bt_conn_ref(conn);
		g_status_pkt.state_flags |= SPEN_STATUS_FLAG_CONNECTED;
	}
}

static void on_disconnected(struct bt_conn *conn, uint8_t reason)
{
	ARG_UNUSED(reason);
	if (g_conn == conn) {
		bt_conn_unref(g_conn);
		g_conn = NULL;
	}
	g_event_tx_en = false;
	g_status_notify_en = false;
	g_ack_notify_en = false;
	g_status_pkt.state_flags &= (uint8_t)(~SPEN_STATUS_FLAG_CONNECTED);
	if (g_imu_stream_en) {
		g_imu_stream_en = false;
		if (g_cbs.on_imu_stream_changed != NULL) {
			g_cbs.on_imu_stream_changed(false);
		}
	}
}

BT_CONN_CB_DEFINE(spen_vendor_conn_cbs) = {
	.connected = on_connected,
	.disconnected = on_disconnected,
};

int gatt_vendor_init(void)
{
	memset(&g_status_pkt, 0, sizeof(g_status_pkt));
	g_status_pkt.fw_major = SPEN_FW_VERSION_MAJOR;
	g_status_pkt.fw_minor = SPEN_FW_VERSION_MINOR;
	g_status_pkt.fw_patch = SPEN_FW_VERSION_PATCH;
	g_ack_seq = 0U;
	return 0;
}

void gatt_vendor_register_cbs(const gatt_vendor_cbs_t *cbs)
{
	if (cbs != NULL) {
		g_cbs = *cbs;
	}
}

void gatt_vendor_register_stream_cb(void (*cb)(bool enabled))
{
	g_cbs.on_imu_stream_changed = cb;
}

bool gatt_vendor_is_imu_stream_enabled(void)
{
	return g_imu_stream_en && (g_conn != NULL);
}

int gatt_vendor_notify_event(uint8_t gesture_code, uint8_t confidence, uint32_t ts_ms)
{
	if ((g_conn == NULL) || !g_event_tx_en) {
		return -ENOTCONN;
	}

	spen_event_tx_pkt_t pkt = {
		.opcode = gesture_code,
		.confidence = confidence,
		.profile_id = hid_air_actions_get_profile(),
		.flags = 0x01U,
		.ts_ms = sys_cpu_to_le32(ts_ms),
	};

	return bt_gatt_notify(g_conn, &spen_vendor_svc.attrs[2], &pkt, sizeof(pkt));
}

int gatt_vendor_notify_imu(const struct imu_sample *sample)
{
	if ((g_conn == NULL) || !g_imu_stream_en) {
		return -ENOTCONN;
	}
	if (sample == NULL) {
		return -EINVAL;
	}

	spen_imu_stream_pkt_t pkt = {
		.qx_q14   = sys_cpu_to_le16((uint16_t)clamp_i16(sample->qx * 16384.0f)),
		.qy_q14   = sys_cpu_to_le16((uint16_t)clamp_i16(sample->qy * 16384.0f)),
		.qz_q14   = sys_cpu_to_le16((uint16_t)clamp_i16(sample->qz * 16384.0f)),
		.qw_q14   = sys_cpu_to_le16((uint16_t)clamp_i16(sample->qw * 16384.0f)),
		.gx_dps10 = sys_cpu_to_le16((uint16_t)clamp_i16(sample->gx_dps * 10.0f)),
		.gy_dps10 = sys_cpu_to_le16((uint16_t)clamp_i16(sample->gy_dps * 10.0f)),
		.gz_dps10 = sys_cpu_to_le16((uint16_t)clamp_i16(sample->gz_dps * 10.0f)),
		.ax_mg    = sys_cpu_to_le16((uint16_t)clamp_i16(sample->ax_g * 1000.0f)),
		.ts_ms    = sys_cpu_to_le32((uint32_t)sample->ts_ms),
	};

	return bt_gatt_notify(g_conn, &spen_vendor_svc.attrs[5], &pkt, sizeof(pkt));
}

int gatt_vendor_update_status(uint16_t voltage_mv, uint8_t soc_pct,
			      bool charging, bool buzzer_allowed,
			      bool imu_120hz)
{
	uint8_t flags = 0U;
	if (charging)       { flags |= SPEN_STATUS_FLAG_CHARGING; }
	if (buzzer_allowed) { flags |= SPEN_STATUS_FLAG_BUZZER_ALLOWED; }
	if (imu_120hz)      { flags |= SPEN_STATUS_FLAG_IMU_120HZ; }
	if (g_conn != NULL) { flags |= SPEN_STATUS_FLAG_CONNECTED; }

	g_status_pkt.batt_mv        = sys_cpu_to_le16(voltage_mv);
	g_status_pkt.soc_pct        = soc_pct;
	g_status_pkt.state_flags    = flags;
	g_status_pkt.active_profile = hid_air_actions_get_profile();
	g_status_pkt.beacon_mask    = ble_multi_adv_get_beacon_mask();
	g_status_pkt.uptime_s       = sys_cpu_to_le32((uint32_t)(k_uptime_get() / 1000LL));

	if ((g_conn == NULL) || !g_status_notify_en) {
		return 0;
	}
	return bt_gatt_notify(g_conn, &spen_vendor_svc.attrs[8],
			      &g_status_pkt, sizeof(g_status_pkt));
}

int gatt_vendor_notify_ack(uint8_t cmd_id, uint8_t status, uint16_t detail)
{
	if ((g_conn == NULL) || !g_ack_notify_en) {
		return -ENOTCONN;
	}

	spen_control_ack_pkt_t pkt = {
		.cmd_id = cmd_id,
		.status = status,
		.detail = sys_cpu_to_le16(detail),
		.seq    = sys_cpu_to_le16(++g_ack_seq),
	};

	return bt_gatt_notify(g_conn, &spen_vendor_svc.attrs[13], &pkt, sizeof(pkt));
}
