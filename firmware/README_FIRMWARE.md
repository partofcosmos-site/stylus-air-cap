# S-Pen Phantom — Firmware Build, Flashing & Provisioning Guide

Zephyr RTOS / Nordic nRF Connect SDK (**NCS v3.3+**) firmware for the **nRF54L15** ultra-miniature S-Pen BLE tracker and Air Actions controller (`nrf54l15dk/nrf54l15/cpuapp`).

---

## 1. Architecture & Source Map

All application sources are declared in `firmware/CMakeLists.txt` with public headers in `firmware/include/` and board pinmux in `firmware/boards/nrf54l15dk_nrf54l15_cpuapp.overlay`.

| Module | Source / Header | Responsibility |
| :--- | :--- | :--- |
| Main App | `src/main.c` | WDT31 init/feed, GPIO ISRs (`BTN_AIR_ACT_N` P0.03, `IMU_INT1` P0.02) deferred to `k_work`, on-demand 120 Hz IMU polling vs. 10.5 µA ASC idle, 60 s battery monitor (`< 3.50 V` buzzer inhibit, `< 3.35 V` System-OFF), dual-path gesture dispatch |
| BLE Multi-Adv | `src/ble_multi_adv.c` / `include/ble_multi_adv.h` | 3 concurrent legacy-PDU advertising sets: Set 0 Connectable HOGP/Vendor GATT (`BT_ID_DEFAULT`), Set 1 Apple Find My 28-byte P-224 (Random Static MAC `addr[5] \|= 0xC0`), Set 2 Google FHN/FMDN `0xFEAA` 20-byte SECP160R1 EID (`0x40` normal / `0x41` UTP) |
| Air Actions HID | `src/hid_air_actions.c` / `include/hid_air_actions.h` | Native zero-root composite BLE HOGP HID (Keyboard / Consumer / Mouse) mapping gesture codes `0x10..0x31` |
| Vendor GATT | `src/gatt_vendor.c` / `include/gatt_vendor.h` | Companion app telemetry (`STATUS`), gesture event notifications, raw 120 Hz `IMU_STREAM` toggle, and Find My / FHN key provisioning |
| 6-Axis IMU | `src/imu_lsm6dsv16x.c` / `include/imu_lsm6dsv16x.h` | ST LSM6DSV16X over 400 kHz TWIM30 (`i2c30`, `0x6a`, `P0.00` SDA / `P0.01` SCL); transitions between 10.5 µA ASC idle and 120 Hz active gesture capture |
| Gesture Engine | `src/gesture_engine.c` / `include/gesture_engine.h` | On-chip click/flick/circle gesture classifier producing codes `0x10..0x31` with confidence scores |
| Buzzer & LED | `src/buzzer_led.c` / `include/buzzer_led.h` | 4-channel `pwm20` driver: 4 kHz piezo buzzer (`P1.01`) + RGB LED (`P1.00` R, `P1.02` G, `P1.03` B; NFCT freed via `&uicr { nfct-pins-as-gpios; }`) |
| Power & SAADC | `src/power_adc.c` / `include/power_adc.h` | Gated battery divider (`ADC_EN` `P0.04` + `SAADC AIN0` `P1.04`, 12-bit, gain 1/2) and charger status (`CHG_STAT_N` `P1.05`) |

---

## 2. Building with nRF Connect SDK (NCS v3.3+)

### Prerequisites
- **nRF Connect SDK v3.3.0+** (`west`, Zephyr RTOS, `arm-zephyr-eabi` toolchain via Zephyr SDK or `nrfutil toolchain-manager`)
- **CMake 3.20+**, **Ninja 1.11+**, **Python 3.10+**
- **nRF Util (`nrfutil`)** with the `device` subcommand (`nrfutil install device`), or SEGGER J-Link / `pyocd`

### Production Release Build (Low-Power, Logging Disabled)
`prj.conf` ships with `CONFIG_LOG=n`, `CONFIG_SERIAL=n`, `CONFIG_UART_CONSOLE=n`, and internal 32 kHz LFRC (`CONFIG_CLOCK_CONTROL_NRF_K32SRC_RC=y`, no external LFXO).

```bash
cd firmware

# Clean production build (Zephyr automatically picks up boards/nrf54l15dk_nrf54l15_cpuapp.overlay)
west build -b nrf54l15dk/nrf54l15/cpuapp -p always -- -DDTC_OVERLAY_FILE=boards/nrf54l15dk_nrf54l15_cpuapp.overlay
```

Build outputs are generated under `firmware/build/`:
- `build/merged.hex` — full flashable image (recommended for production flashing)
- `build/spen_phantom/zephyr/zephyr.hex` / `zephyr.elf` — application image & symbols

### Bench Bring-Up Build (RTT Logging Enabled)
To inspect `LOG_INF`/`LOG_WRN` messages over SEGGER RTT without enabling UART pins (`P1.04`/`P1.05` are dedicated to SAADC and `CHG_STAT_N`):

```bash
west build -b nrf54l15dk/nrf54l15/cpuapp -p always -- \
  -DDTC_OVERLAY_FILE=boards/nrf54l15dk_nrf54l15_cpuapp.overlay \
  -DCONFIG_LOG=y \
  -DCONFIG_LOG_DEFAULT_LEVEL=3 \
  -DCONFIG_USE_SEGGER_RTT=y \
  -DCONFIG_LOG_BACKEND_RTT=y \
  -DCONFIG_LOG_BACKEND_UART=n
```

Attach with `JLinkRTTViewer` (device `nRF54L15_M33`, interface `SWD`, speed `4000 kHz`).

---

## 3. 4-Pad Pogo SWD Flashing

The S-Pen Phantom PCB exposes a 4-pad bottom-side SWD pogo landing (1.27 mm pitch) for zero-connector programming:

| Pogo Pad | Signal | Notes |
| :---: | :--- | :--- |
| 1 | `VDD` (`VREF`) | Target rail sense (`1.8 V–3.3 V`); do **not** back-power a depleted 12 mAh LiPo at > 3.6 V |
| 2 | `SWDIO` | Bidirectional Serial Wire Data |
| 3 | `SWDCLK` | Serial Wire Clock (≤ 4 MHz) |
| 4 | `GND` | Common ground reference |

> **System-OFF Wake Note:** If the board entered undervoltage `System-OFF` (`< 3.35 V`), hold `BTN_AIR_ACT_N` or connect USB-C charge power (`CHG_STAT_N` active) before attaching the SWD probe, or run `nrfutil device recover` first.

### Option A — nRF54L15-DK (On-Board J-Link OB via `P19` Debug Out)
1. Connect the 4-pad pogo cable from the nRF54L15-DK `P19` (Debug Out) header (`VTG`, `SWDIO`, `SWDCLK`, `GND`) to the S-Pen Phantom PCB.
2. Verify the DK detects the external target voltage (`VTG` sense automatically routes SWD to `P19`).
3. Flash via `west` or `nrfutil`:

```bash
# Via west (uses nrfutil/jlink runner)
west flash

# Or explicitly via nrfutil device
nrfutil device recover --traits jlink
nrfutil device program --firmware build/merged.hex --traits jlink --options chip_erase_mode=ERASE_ALL,reset=RESET_SYSTEM
```

### Option B — Standalone SEGGER J-Link (EDU Mini / Base / Plus)
```bash
west flash --runner jlink --dev-id <JLINK_SERIAL>
```
Or directly with `JLinkExe`:
```text
JLinkExe -device nRF54L15_M33 -if SWD -speed 4000 -autoconnect 1
J-Link> erase
J-Link> loadfile build/merged.hex
J-Link> r
J-Link> g
J-Link> exit
```

### Option C — CMSIS-DAP / DAPLink (`pyocd`)
```bash
west flash --runner pyocd
# Or directly:
pyocd flash -t nrf54l15 -e chip build/merged.hex
```

---

## 4. Provisioning Apple Find My & Google FHN Keys

On first boot, Set 0 (`SPen Phantom`, connectable HOGP + Vendor GATT) starts immediately. Set 1 (**Apple Find My**) and Set 2 (**Google Find Hub Network / FMDN**) remain inactive until their keys are provisioned and persisted to NVS (`spen/findmy_key` and `spen/fhn_eid`).

### Method A — Automated CLI (`tools/provision_keys.py`)
```bash
# Install BLE client dependency (once)
pip install bleak cryptography

# Generate fresh P-224 (Apple Find My) + SECP160R1 EID (Google FHN) keys and provision over BLE
python tools/provision_keys.py --device-name "SPen Phantom" --generate-all

# Or provision pre-generated keys explicitly
python tools/provision_keys.py \
  --device-name "SPen Phantom" \
  --findmy-key-hex <56_HEX_CHARS_28_BYTES> \
  --fhn-eid-hex <40_HEX_CHARS_20_BYTES> \
  --fhn-flags 0x00

# Disable/clear a beacon by writing all-zero bytes
python tools/provision_keys.py --device-name "SPen Phantom" --clear-findmy
```

### Method B — Browser Web-BLE Provisioning
1. Open the companion Web-BLE configurator in Chrome, Edge, or BrowserOS (HTTPS or `http://localhost`).
2. Click **Connect** and select `SPen Phantom` (accept BLE SMP pairing if prompted — HOGP/Vendor GATT uses encrypted bonding via `CONFIG_BT_SMP=y`).
3. Paste or generate:
   - **Apple Find My Public Key (28 bytes):** Firmware derives Set 1's Random Static MAC from `key[0..5]` with `addr[5] |= 0xC0`, stores it in NVS (`spen/findmy_key`), and starts Set 1.
   - **Google FHN EID (20 bytes) + Hashed Flags (1 byte):** Firmware stores it in NVS (`spen/fhn_eid`), rotates Set 2's address (unless UTP mode `0x41` is active), and starts Set 2 (`0xFEAA`).
4. Confirm the `STATUS` characteristic reports beacon bitmask `0x07` (`HID=0x01 | FindMy=0x02 | FHN=0x04`).

---

## 5. Running Host Unit Tests

Pure-C logic modules (`gesture_engine`, battery SoC curve / hysteresis, and BLE advertising payload encoders) can be verified without hardware using either native host C tests or Zephyr `native_sim`.

### Zephyr Twister (`native_sim`)
```bash
west twister -p native_sim -T firmware/tests -v
```

### Standalone Host C Compiler (Zero Zephyr SDK Required)
If `firmware/tests/` includes standalone host test harnesses (e.g., `test_gesture_engine.c`, `test_ble_packets.c`):
```bash
cd firmware/tests
gcc -std=c11 -Wall -Wextra -Werror -I../include test_gesture_engine.c ../src/gesture_engine.c -lm -o test_gesture_engine
./test_gesture_engine
```

---

## 6. Power & Safety Verification Checklist

| State | Expected Behavior |
| :--- | :--- |
| Idle (button released, `IMU_STREAM=0`) | LSM6DSV16X in 10.5 µA ASC idle; nRF54L15 in `System-ON` sleep; WDT31 paused in sleep, fed every 2.5 s |
| Active (`BTN_AIR_ACT_N` held or `IMU_STREAM=1`) | IMU switches to 120 Hz (`8333 µs` poll); 12 s stuck-button safety timeout returns IMU to ASC idle |
| Battery `< 3.50 V` | Piezo buzzer disabled (`3.60 V` re-enable hysteresis) to prevent brownout on the 12 mAh LiPo |
| Battery `< 3.35 V` (not charging) | Advertising + IMU stopped; `BTN_AIR_ACT_N` and `CHG_STAT_N` armed as level wake; `sys_poweroff()` entered |
