/*
 * S-Pen Phantom — Main Zephyr RTOS Application Entry Point
 * Target: Nordic nRF54L15 (nrf54l15dk/nrf54l15/cpuapp), NCS v3.3+
 *
 * Responsibilities:
 *  - Hardware Watchdog (WDT31) initialization and periodic feeding
 *  - Deterministic subsystem bring-up: ADC/power, PWM buzzer/LED, LSM6DSV16X IMU,
 *    gesture engine, Vendor GATT, HOGP HID Air Actions, bt_enable() +
 *    settings_load() + 3-set BLE advertising (ble_multi_adv_init/start_all)
 *  - Zero-blocking ISR callbacks for BTN_AIR_ACT_N (P0.03, both edges) and
 *    IMU_INT1 (P0.02, rising edge) deferred to Zephyr system workqueue
 *  - On-demand 120 Hz IMU polling active ONLY while BTN_AIR_ACT_N is held or
 *    Vendor GATT IMU_STREAM is enabled, returning to 10.5 uA ASC idle mode
 *    immediately after release or safety timeout
 *  - 60-second battery monitor updating BAS, Apple Find My status byte, and
 *    Vendor STATUS, inhibiting buzzer below 3.50 V (3.60 V hysteresis), and
 *    entering System-OFF below 3.35 V
 *  - Dual-path gesture dispatcher routing codes 0x10..0x31 simultaneously to
 *    native zero-root HOGP HID and Vendor GATT notifications
 *
 * SPDX-License-Identifier: MIT
 */

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/services/bas.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/poweroff.h>

#include "ble_multi_adv.h"
#include "buzzer_led.h"
#include "gatt_vendor.h"
#include "gesture_engine.h"
#include "hid_air_actions.h"
#include "imu_lsm6dsv16x.h"
#include "power_adc.h"

LOG_MODULE_REGISTER(spen_main, LOG_LEVEL_INF);

/* -------------------------------------------------------------------------
 * Devicetree Hardware Bindings (matches nrf54l15dk_nrf54l15_cpuapp.overlay)
 * ------------------------------------------------------------------------- */
#define AIR_BTN_NODE  DT_ALIAS(air_btn)
#define IMU_INT1_NODE DT_ALIAS(imu_int1)
#define CHG_STAT_NODE DT_ALIAS(chg_stat)
#define WDT_NODE      DT_ALIAS(watchdog0)

BUILD_ASSERT(DT_NODE_HAS_STATUS(AIR_BTN_NODE, okay), "air-btn alias missing");
BUILD_ASSERT(DT_NODE_HAS_STATUS(IMU_INT1_NODE, okay), "imu-int1 alias missing");
BUILD_ASSERT(DT_NODE_HAS_STATUS(CHG_STAT_NODE, okay), "chg-stat alias missing");
BUILD_ASSERT(DT_NODE_HAS_STATUS(WDT_NODE, okay), "watchdog0 alias missing");

static const struct gpio_dt_spec btn_air_act = GPIO_DT_SPEC_GET(AIR_BTN_NODE, gpios);
static const struct gpio_dt_spec imu_int1 = GPIO_DT_SPEC_GET(IMU_INT1_NODE, gpios);
static const struct gpio_dt_spec chg_stat = GPIO_DT_SPEC_GET(CHG_STAT_NODE, gpios);
static const struct device *const wdt_dev = DEVICE_DT_GET(WDT_NODE);

/* -------------------------------------------------------------------------
 * Timing, Battery Protection & Gesture Code Constants
 * ------------------------------------------------------------------------- */
#define WDT_TIMEOUT_MS                10000U
#define WDT_FEED_INTERVAL_MS          2500U

#define BTN_DEBOUNCE_MS               20U
#define IMU_POLL_PERIOD_US            8333U   /* 120 Hz active gesture sampling */
#define IMU_ACTIVE_SAFETY_TIMEOUT_MS  12000U  /* Guard against stuck button */

#define BATT_MONITOR_INTERVAL_SEC     60U
#define BATT_BUZZER_DISABLE_MV        3500U   /* Protect 12 mAh LiPo from sag */
#define BATT_BUZZER_REENABLE_MV       3600U   /* 100 mV recovery hysteresis */
#define BATT_SYSTEM_OFF_MV            3350U   /* Hard undervoltage cutoff */

#define GESTURE_CODE_MIN              0x10U
#define GESTURE_CODE_MAX              0x31U

/* Apple Find My Offline Finding status byte battery bits (bits 7:6) */
#define FINDMY_BATT_FULL              0x00U
#define FINDMY_BATT_MEDIUM            0x40U
#define FINDMY_BATT_LOW               0x80U
#define FINDMY_BATT_CRITICAL          0xC0U

/* -------------------------------------------------------------------------
 * Runtime State & Workqueue Objects
 * ------------------------------------------------------------------------- */
static struct gpio_callback btn_gpio_cb;
static struct gpio_callback imu_int_gpio_cb;

static int wdt_channel_id = -1;

static atomic_t btn_raw_pending = ATOMIC_INIT(0);
static bool btn_is_held;
static bool imu_in_120hz_mode;
static bool buzzer_allowed = true;
static int64_t btn_press_started_ms;

static struct k_work_delayable btn_debounce_work;
static struct k_work imu_int_work;
static struct k_work_delayable imu_poll_work;
static struct k_work_delayable batt_monitor_work;

/* -------------------------------------------------------------------------
 * Dual-Path Gesture Event Dispatcher (Native HOGP HID + Vendor GATT)
 * ------------------------------------------------------------------------- */
static void dispatch_gesture_event(uint8_t gesture_code, uint8_t confidence)
{
	int err_hid;
	int err_gatt;
	uint32_t ts_ms;

	if ((gesture_code < GESTURE_CODE_MIN) || (gesture_code > GESTURE_CODE_MAX)) {
		return;
	}

	ts_ms = k_uptime_get_32();

	/* Path 1: Zero-root native Samsung/Android/Desktop HOGP HID report */
	err_hid = hid_air_actions_send_gesture(gesture_code);
	if ((err_hid != 0) && (err_hid != -ENOTCONN)) {
		LOG_WRN("HOGP gesture 0x%02x send failed: %d", gesture_code, err_hid);
	}

	/* Path 2: Vendor GATT notification to S-Pen Phantom Android companion */
	err_gatt = gatt_vendor_notify_event(gesture_code, confidence, ts_ms);
	if ((err_gatt != 0) && (err_gatt != -ENOTCONN)) {
		LOG_WRN("Vendor GATT gesture 0x%02x notify failed: %d", gesture_code, err_gatt);
	}

	if (buzzer_allowed) {
		buzzer_led_indicate_gesture(gesture_code);
	}
}

/* -------------------------------------------------------------------------
 * IMU Power-State Transitions (120 Hz Active <-> 10.5 uA ASC Idle)
 * ------------------------------------------------------------------------- */
static void imu_enter_active_120hz(void)
{
	int err;

	if (!imu_in_120hz_mode) {
		err = imu_set_active_120hz();
		if (err != 0) {
			LOG_ERR("Failed to enter 120 Hz IMU mode: %d", err);
			return;
		}
		imu_in_120hz_mode = true;
	}

	k_work_reschedule(&imu_poll_work, K_NO_WAIT);
}

static void imu_return_to_idle_asc(void)
{
	int err;

	k_work_cancel_delayable(&imu_poll_work);

	if (imu_in_120hz_mode) {
		err = imu_set_idle_asc();
		if (err != 0) {
			LOG_ERR("Failed to drop IMU to 10.5 uA ASC idle: %d", err);
			return;
		}
		imu_in_120hz_mode = false;
	}
}

static bool imu_should_stay_active(void)
{
	if (gatt_vendor_is_imu_stream_enabled()) {
		return true;
	}

	if (btn_is_held) {
		int64_t held_ms = k_uptime_get() - btn_press_started_ms;

		if (held_ms < IMU_ACTIVE_SAFETY_TIMEOUT_MS) {
			return true;
		}
		LOG_WRN("BTN_AIR_ACT_N held > %u ms; dropping IMU to ASC idle",
			IMU_ACTIVE_SAFETY_TIMEOUT_MS);
	}

	return false;
}

/* -------------------------------------------------------------------------
 * System-OFF Safe Shutdown (< 3.35 V Undervoltage Protection)
 * ------------------------------------------------------------------------- */
static void enter_undervoltage_system_off(uint16_t voltage_mv)
{
	LOG_WRN("Critical battery %u mV (< %u mV); entering System-OFF",
		voltage_mv, BATT_SYSTEM_OFF_MV);

	k_work_cancel_delayable(&btn_debounce_work);
	k_work_cancel_delayable(&imu_poll_work);
	k_work_cancel_delayable(&batt_monitor_work);

	imu_return_to_idle_asc();
	buzzer_led_set_buzzer_enabled(false);
	buzzer_led_all_off();
	(void)ble_multi_adv_stop_all();

	/* Configure wake-on-charger-connect (CHG_STAT_N) and button press */
	(void)gpio_pin_interrupt_configure_dt(&imu_int1, GPIO_INT_DISABLE);
	(void)gpio_pin_interrupt_configure_dt(&btn_air_act, GPIO_INT_LEVEL_ACTIVE);
	(void)gpio_pin_interrupt_configure_dt(&chg_stat, GPIO_INT_LEVEL_ACTIVE);

	sys_poweroff();
}

static uint8_t encode_findmy_battery_status(uint8_t soc_pct)
{
	if (soc_pct > 80U) {
		return FINDMY_BATT_FULL;
	}
	if (soc_pct > 50U) {
		return FINDMY_BATT_MEDIUM;
	}
	if (soc_pct > 20U) {
		return FINDMY_BATT_LOW;
	}
	return FINDMY_BATT_CRITICAL;
}

/* -------------------------------------------------------------------------
 * Workqueue Handlers (All I2C / BLE / ADC Execution Happens Here, Never ISR)
 * ------------------------------------------------------------------------- */
static void imu_poll_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);

	struct imu_sample sample;
	struct gesture_result res;
	int err;

	if (!imu_should_stay_active()) {
		imu_return_to_idle_asc();
		return;
	}

	err = imu_read_sample(&sample);
	if (err == 0) {
		if (gatt_vendor_is_imu_stream_enabled()) {
			(void)gatt_vendor_notify_imu(&sample);
		}

		if (btn_is_held) {
			if (gesture_engine_feed_sample(&sample, &res)) {
				dispatch_gesture_event(res.code, res.confidence);
			}
		}
	} else if (err != -EAGAIN) {
		LOG_WRN("IMU sample read failed: %d", err);
	}

	if (imu_should_stay_active()) {
		k_work_schedule(&imu_poll_work, K_USEC(IMU_POLL_PERIOD_US));
	} else {
		imu_return_to_idle_asc();
	}
}

static void btn_debounce_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);

	struct gesture_result res;
	int pin_val;
	int64_t now_ms;

	atomic_clear(&btn_raw_pending);

	pin_val = gpio_pin_get_dt(&btn_air_act);
	if (pin_val < 0) {
		LOG_ERR("BTN_AIR_ACT_N read failed: %d", pin_val);
		return;
	}

	now_ms = k_uptime_get();

	if ((pin_val == 1) && !btn_is_held) {
		/* Button pressed (active-low mapped to logical 1 by DT flag) */
		btn_is_held = true;
		btn_press_started_ms = now_ms;
		(void)ble_multi_adv_set_hid_fast_mode(true);
		gesture_engine_on_button_press(now_ms);
		imu_enter_active_120hz();
	} else if ((pin_val == 0) && btn_is_held) {
		/* Button released: finalize gesture/click classification */
		btn_is_held = false;
		if (gesture_engine_on_button_release(now_ms, &res)) {
			dispatch_gesture_event(res.code, res.confidence);
		}

		if (!gatt_vendor_is_imu_stream_enabled()) {
			imu_return_to_idle_asc();
		}
	}
}

static void imu_int_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);

	uint8_t wake_src = 0U;
	int err;

	err = imu_read_int1_source(&wake_src);
	if (err != 0) {
		LOG_WRN("IMU INT1 source read failed: %d", err);
		return;
	}

	/* Switch connectable HID adv interval based on motion/stationary wake */
	(void)ble_multi_adv_set_hid_fast_mode(wake_src != 0U);
}

static void batt_monitor_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);

	struct power_battery_status batt;
	int chg_pin;
	int err;

	err = power_adc_sample(&batt);
	if (err != 0) {
		LOG_WRN("Battery ADC sample failed: %d", err);
		goto reschedule;
	}

	chg_pin = gpio_pin_get_dt(&chg_stat);
	if (chg_pin >= 0) {
		batt.charging = (chg_pin == 1);
	}

	/* Update standard BLE Battery Service (0x180F) and Apple Find My status */
	(void)bt_bas_set_battery_level(batt.soc_pct);
	(void)ble_multi_adv_set_findmy_status(encode_findmy_battery_status(batt.soc_pct));

	/* Apply buzzer brownout protection with hysteresis */
	if (batt.voltage_mv < BATT_BUZZER_DISABLE_MV) {
		if (buzzer_allowed) {
			buzzer_allowed = false;
			buzzer_led_set_buzzer_enabled(false);
		}
	} else if (batt.voltage_mv >= BATT_BUZZER_REENABLE_MV) {
		if (!buzzer_allowed) {
			buzzer_allowed = true;
			buzzer_led_set_buzzer_enabled(true);
		}
	}

	/* Update Vendor GATT STATUS characteristic */
	(void)gatt_vendor_update_status(batt.voltage_mv, batt.soc_pct,
					batt.charging, buzzer_allowed,
					imu_in_120hz_mode);

	/* Hard System-OFF protection below 3.35 V when not charging */
	if ((batt.voltage_mv < BATT_SYSTEM_OFF_MV) && !batt.charging) {
		enter_undervoltage_system_off(batt.voltage_mv);
		return;
	}

reschedule:
	k_work_schedule(&batt_monitor_work, K_SECONDS(BATT_MONITOR_INTERVAL_SEC));
}

/* -------------------------------------------------------------------------
 * Vendor GATT Control Callback (IMU_STREAM Toggle from Android Companion)
 * ------------------------------------------------------------------------- */
static void on_imu_stream_state_changed(bool enabled)
{
	if (enabled) {
		imu_enter_active_120hz();
	} else if (!btn_is_held) {
		imu_return_to_idle_asc();
	}
}

/* -------------------------------------------------------------------------
 * GPIO Interrupt Service Routines (Strictly Non-Blocking, Workqueue Defer)
 * ------------------------------------------------------------------------- */
static void btn_air_act_isr(const struct device *port,
			    struct gpio_callback *cb,
			    uint32_t pins)
{
	ARG_UNUSED(port);
	ARG_UNUSED(cb);
	ARG_UNUSED(pins);

	atomic_set(&btn_raw_pending, 1);
	k_work_reschedule(&btn_debounce_work, K_MSEC(BTN_DEBOUNCE_MS));
}

static void imu_int1_isr(const struct device *port,
			 struct gpio_callback *cb,
			 uint32_t pins)
{
	ARG_UNUSED(port);
	ARG_UNUSED(cb);
	ARG_UNUSED(pins);

	k_work_submit(&imu_int_work);
}

/* -------------------------------------------------------------------------
 * Hardware Watchdog & GPIO Initialization Helpers
 * ------------------------------------------------------------------------- */
static int watchdog_init(void)
{
	struct wdt_timeout_cfg wdt_cfg = {
		.window = {
			.min = 0U,
			.max = WDT_TIMEOUT_MS,
		},
		.callback = NULL,
		.flags = WDT_FLAG_RESET_SOC,
	};
	int err;

	if (!device_is_ready(wdt_dev)) {
		LOG_ERR("Watchdog device not ready");
		return -ENODEV;
	}

	wdt_channel_id = wdt_install_timeout(wdt_dev, &wdt_cfg);
	if (wdt_channel_id < 0) {
		LOG_ERR("Watchdog install timeout failed: %d", wdt_channel_id);
		return wdt_channel_id;
	}

	err = wdt_setup(wdt_dev, WDT_OPT_PAUSE_HALTED_BY_DBG | WDT_OPT_PAUSE_IN_SLEEP);
	if (err != 0) {
		LOG_ERR("Watchdog setup failed: %d", err);
		return err;
	}

	return 0;
}

static int gpio_interrupts_init(void)
{
	int err;

	if (!gpio_is_ready_dt(&btn_air_act) ||
	    !gpio_is_ready_dt(&imu_int1) ||
	    !gpio_is_ready_dt(&chg_stat)) {
		LOG_ERR("GPIO controllers not ready");
		return -ENODEV;
	}

	err = gpio_pin_configure_dt(&btn_air_act, GPIO_INPUT);
	if (err != 0) {
		return err;
	}

	err = gpio_pin_configure_dt(&imu_int1, GPIO_INPUT);
	if (err != 0) {
		return err;
	}

	err = gpio_pin_configure_dt(&chg_stat, GPIO_INPUT);
	if (err != 0) {
		return err;
	}

	/* BTN_AIR_ACT_N (P0.03): both edges -> debounced workqueue */
	gpio_init_callback(&btn_gpio_cb, btn_air_act_isr, BIT(btn_air_act.pin));
	err = gpio_add_callback(btn_air_act.port, &btn_gpio_cb);
	if (err != 0) {
		return err;
	}
	err = gpio_pin_interrupt_configure_dt(&btn_air_act, GPIO_INT_EDGE_BOTH);
	if (err != 0) {
		return err;
	}

	/* IMU_INT1 (P0.02): rising edge -> non-blocking workqueue */
	gpio_init_callback(&imu_int_gpio_cb, imu_int1_isr, BIT(imu_int1.pin));
	err = gpio_add_callback(imu_int1.port, &imu_int_gpio_cb);
	if (err != 0) {
		return err;
	}
	err = gpio_pin_interrupt_configure_dt(&imu_int1, GPIO_INT_EDGE_RISING);
	if (err != 0) {
		return err;
	}

	return 0;
}

/* -------------------------------------------------------------------------
 * Application Entry Point
 * ------------------------------------------------------------------------- */
int main(void)
{
	int err;

	k_work_init_delayable(&btn_debounce_work, btn_debounce_work_handler);
	k_work_init(&imu_int_work, imu_int_work_handler);
	k_work_init_delayable(&imu_poll_work, imu_poll_work_handler);
	k_work_init_delayable(&batt_monitor_work, batt_monitor_work_handler);

	/* 1. Hardware Watchdog */
	err = watchdog_init();
	if (err != 0) {
		LOG_ERR("WDT init failed: %d", err);
	}

	/* 2. Power & Battery SAADC */
	err = power_adc_init();
	if (err != 0) {
		LOG_ERR("power_adc_init failed: %d", err);
		return err;
	}

	/* 3. PWM Piezo Buzzer & RGB Status LED */
	err = buzzer_led_init();
	if (err != 0) {
		LOG_ERR("buzzer_led_init failed: %d", err);
		return err;
	}

	/* 4. LSM6DSV16X 6-Axis IMU (defaults to 10.5 uA ASC idle mode) */
	err = imu_init();
	if (err != 0) {
		LOG_ERR("imu_init failed: %d", err);
		return err;
	}

	/* 5. On-Chip Gesture Classifier */
	err = gesture_engine_init();
	if (err != 0) {
		LOG_ERR("gesture_engine_init failed: %d", err);
		return err;
	}

	/* 6. Vendor GATT Service & Companion Callbacks */
	err = gatt_vendor_init();
	if (err != 0) {
		LOG_ERR("gatt_vendor_init failed: %d", err);
		return err;
	}
	gatt_vendor_register_stream_cb(on_imu_stream_state_changed);

	/* 7. Native Zero-Root BLE HOGP HID Air Actions */
	err = hid_air_actions_init();
	if (err != 0) {
		LOG_ERR("hid_air_actions_init failed: %d", err);
		return err;
	}

	/* 8. BLE Stack Enable + Persistent NVS Settings + 3-Set Multi-Adv */
	err = bt_enable(NULL);
	if (err != 0) {
		LOG_ERR("bt_enable failed: %d", err);
		return err;
	}

	if (IS_ENABLED(CONFIG_SETTINGS)) {
		err = settings_load();
		if (err != 0) {
			LOG_ERR("settings_load failed: %d", err);
		}
	}

	err = ble_multi_adv_init();
	if (err != 0) {
		LOG_ERR("ble_multi_adv_init failed: %d", err);
		return err;
	}

	err = ble_multi_adv_start_all();
	if (err != 0) {
		LOG_ERR("ble_multi_adv_start_all failed: %d", err);
		return err;
	}

	/* 9. Arm GPIO Interrupts (BTN_AIR_ACT_N + IMU_INT1) */
	err = gpio_interrupts_init();
	if (err != 0) {
		LOG_ERR("gpio_interrupts_init failed: %d", err);
		return err;
	}

	/* 10. Trigger Immediate Initial Battery Check, then Every 60 Seconds */
	k_work_schedule(&batt_monitor_work, K_NO_WAIT);

	LOG_INF("S-Pen Phantom firmware started (adv mask=0x%02x)",
		ble_multi_adv_get_beacon_mask());

	/* Main thread idles in System-ON sleep, servicing WDT only */
	while (true) {
		if (wdt_channel_id >= 0) {
			(void)wdt_feed(wdt_dev, wdt_channel_id);
		}
		k_sleep(K_MSEC(WDT_FEED_INTERVAL_MS));
	}

	return 0;
}
