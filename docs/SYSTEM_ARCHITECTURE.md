# S-Pen Phantom (`spen-phantom`) — Complete System Architecture

**Document ID:** `docs/SYSTEM_ARCHITECTURE.md`  
**Target Host:** Samsung Galaxy Tab S9 FE+ S Pen (`EJ-PX510`, passive Wacom EMR)  
**Hardware Revision:** Rev A (`JLC04081H-7628`, 4-Layer 0.8 mm, 8.0 × 30.2 mm)  
**Firmware Platform:** Zephyr RTOS / nRF Connect SDK (`nRF54L15-QFAA-R`)  
**Date Anchor:** 2026-12-09  

---

## 1. Problem Statement & Design Constraints

The stock Samsung Galaxy Tab S9 FE+ S Pen (`EJ-PX510`) is a **purely passive Wacom EMR stylus** (`531.25 / 562.50 / 593.75 kHz` resonant LC tank). Unlike the flagship Bluetooth S Pen Pro / S Pen BLE, it lacks Air Actions, remote shutter/presentation control, and lost-pen tracking—making it easy to misplace and incapable of gesture-driven productivity.

**`spen-phantom`** adds four active capabilities inside a slip-on **PA12 3D-printed rear tailcap** (`z = 146.0–176.2 mm`) with **zero physical modification to the `EJ-PX510` pen** and **zero Wacom EMR degradation**:

1. **Apple Find My** offline crowdsourced tracking (Set 1 non-connectable beacon).
2. **Google Find Hub (FMDN)** Android crowdsourced tracking (Set 2 EID beacon).
3. **Full Air Actions** via 6-axis IMU (`LSM6DSV16XTR`) + tailcap button (`GT-TC024C`) over native **BLE HOGP** and **Vendor GATT**.
4. **Acoustic Find-Me** via a differential-driven `4 kHz` piezo buzzer (`MLT-5020`) + RGB status LED (`XL-1615RGBC-RF`).

### Hard Architectural Invariants
- **Zero Pen Modification:** The active module sits strictly behind the stock pen body (`z = 146.0–176.2 mm`), leaving the `EJ-PX510` ferrite (`z = 4–19 mm`) and LC PCB (`z = 19–55 mm`) completely untouched.
- **Zero EMR Interference (`> 80 dB` Isolation):** Axial separation provides `84.3–85.8 dB` magnetic dipole $1/r^3$ isolation at `z >= 146.0 mm`. Using a pure linear LDO (`TPS7A0218PDBVR`, `25 nA` $I_q$) instead of a PFM switching buck (`TPS62840`) eliminates `500–660 kHz` switching harmonics that would otherwise collide directly with the Wacom EMR passband.
- **Turnkey Economic PCBA:** 8.0 mm-wide 4-layer `0.8 mm` `JLC04081H-7628` PCB with in-stock LCSC/JLCPCB components (`Pulse W3008` `C581402`, `0 Ω` Basic bypass `C17168`).

---

## 2. System Block Diagram

```mermaid
flowchart LR
    subgraph PWR["Power & Protection"]
        DOCK["Magnetic Pogo Dock (5V VBUS / SWD)"] --> CHG["MCP73831 (1S LiPo Charger)"]
        CHG --> PROT["XB5353A (1S LiPo Protection)"]
        PROT --> BAT["1S LiPo Cell (3.7V Nominal)"]
        BAT --> LDO["TPS7A0218PDBVR (1.8V Linear LDO, 25nA Iq)"]
        BAT --> LOADSW["SiP32431 (Gated Load Switch + VBAT Divider)"]
    end

    subgraph MCU["Compute & 2.4 GHz Radio"]
        XTAL["TZ2002B (32 MHz HFXO)"] --> SOC["nRF54L15-QFAA-R (Cortex-M33 + BLE 5.4)"]
        LDO --> SOC
        LOADSW -->|"SAADC VBAT_SENSE"| SOC
        SOC -->|"50 Ohm CPWG + 0402 Pi/T"| ANT["Pulse W3008 (C581402, 4.00x4.25mm Keepout)"]
    end

    subgraph SENS["Sensing"]
        IMU["LSM6DSV16XTR (6-Axis IMU, Mode 1 I2C, 0x70)"] -->|"I2C + INT1/INT2"| SOC
        BTN["GT-TC024C (Tailcap Tactile Button)"] -->|"GPIO Wake ISR"| SOC
    end

    subgraph FB["Acoustic & Visual Feedback"]
        SOC -->|"PWM 4kHz Diff"| DRV["2x SI3134KDWA-TP (Dual N-MOSFET Driver)"]
        DRV --> BUZ["MLT-5020 (4 kHz Piezo Buzzer)"]
        SOC -->|"3x PWM / GPIO"| LED["XL-1615RGBC-RF (RGB Status LED)"]
    end

    subgraph HOST["Dual-Path Host Link"]
        ANT -.->|"BLE HOGP (Native HID)"| TAB["Galaxy Tab S9 FE+ / OS Native Air Actions"]
        ANT -.->|"Vendor GATT 50480001..0006"| APP["Kotlin Android Companion App / Chrome Web-BLE"]
        ANT -.->|"Ext Adv Set 1 & Set 2"| NET["Apple Find My + Google Find Hub (FMDN)"]
    end
```

### Subsystem Hardware Summary

| Subsystem | Key Components | Electrical / Interface Spec |
| :--- | :--- | :--- |
| **Power & Protection** | `MCP73831`, `XB5353A`, `TPS7A0218PDBVR`, `SiP32431` | 5 V VBUS via pogo dock (`z = 152–162.5 mm`); `1.80 V` linear rail (zero `500–660 kHz` noise); `SiP32431` gates VBAT divider to `< 10 nA` leakage between SAADC reads. |
| **Compute & Radio** | `nRF54L15-QFAA-R`, `TZ2002B`, `Pulse W3008` (`C581402`) | 128 MHz Cortex-M33, 1.5 MB RRAM, 256 KB RAM; `32 MHz` HFXO; `50 Ω` CPWG (`W = 0.31 mm`, `G = 0.20 mm` on `JLC04081H-7628`) into `W3008` at `z = 172.0–176.2 mm`. |
| **Sensing** | `LSM6DSV16XTR`, `GT-TC024C` | I2C Mode 1 (`400 kHz`), `WHO_AM_I = 0x70`, embedded SFLP/FSM/MLC wakes MCU on motion/gesture; tactile button wakes from System ON/OFF sleep. |
| **Feedback** | `2x SI3134KDWA-TP`, `MLT-5020`, `XL-1615RGBC-RF` | Antiphase `4 kHz` differential drive doubles peak-to-peak voltage across `MLT-5020` piezo from the `1.8 V` / `VBAT` rail; compact `1.6 × 1.5 mm` RGB LED for charge/pair/locate cues. |
| **Dual-Path Host Link** | BLE HOGP + Vendor GATT (`50480001..0006`) | Native HID keyboard/consumer/pointer reports for universal zero-app Air Actions + custom GATT service (`50480001` base UUID through `50480006`) for Kotlin Companion App & Chrome Web-BLE. |

---

## 3. Vendor GATT Service Map (`50480001..0006`)

The custom Vendor GATT service runs concurrently alongside standard BLE HOGP (`0x1812`) and Battery Service (`0x180F`) over the same bonded BLE connection:

| Characteristic UUID | Properties | Access Policy | Payload / Function |
| :--- | :--- | :--- | :--- |
| **`50480001-...`** | Primary Service | — | `spen-phantom` Vendor Service declaration |
| **`50480002-...`** | Notify | Bonded LESC | Live IMU / SFLP quaternion + gesture event stream (`20–50 Hz` when subscribed) |
| **`50480003-...`** | Read, Write | Bonded LESC | Gesture mapping table & sensitivity thresholds (persisted to `nRF54L15` RRAM) |
| **`50480004-...`** | Write (No Rsp / Rsp) | Bonded LESC | Acoustic Find-Me (`MLT-5020` `4 kHz` chirp pattern) & RGB LED control |
| **`50480005-...`** | Read, Notify | Bonded LESC | System telemetry: gated `VBAT` (mV), charge state, IMU temp, RSSI, firmware version |
| **`50480006-...`** | Write | Bonded LESC | Tracking beacon provisioning (Apple Find My pubkey / Google FMDN EID key), state & factory reset |

---

## 4. Concurrency & Zephyr RTOS Task / Workqueue Architecture

The firmware runs on **Zephyr RTOS (nRF Connect SDK)** using an event-driven, zero-polling architecture so the `nRF54L15` spends `> 98%` of idle time in System ON low-power sleep (`~1–2 µA` total system floor with `LSM6DSV16XTR` low-power wake-on-motion active).

### 4.1 Event Pipeline: `ISR -> k_work -> Gesture Engine -> HOGP + GATT`

```mermaid
flowchart LR
    ISR1["GPIO ISR (LSM6DSV16XTR INT1/INT2)"] -->|"k_work_submit_to_queue()"| WQ["Dedicated RT Workqueue (prio 2, stack 2KB)"]
    ISR2["GPIO ISR (GT-TC024C Button)"] -->|"Debounce k_work_delayable"| WQ
    WQ -->|"Burst I2C Read (FIFO + SFLP)"| GEST["Gesture Engine (FSM + Click/Hold/Flick/Circle)"]
    GEST -->|"HID Keycode / Consumer Report"| HOGP["BLE HOGP Dispatcher (0x1812)"]
    GEST -->|"Telemetry / Event Frame"| GATT["Vendor GATT Notifier (50480002)"]
    GATT_RX["GATT Write CB (50480004 / 0006)"] -->|"k_work_submit()"| SYSWQ["System Workqueue (Buzzer PWM / Key Provisioning / RRAM)"]
```

- **Hard ISR Rule:** `INT1/INT2` and `GT-TC024C` ISRs execute in `< 15 µs`, perform zero I2C or BLE calls, and strictly enqueue a `k_work` item onto the dedicated high-priority sensor/gesture workqueue (`sensor_wq`).
- **Gesture Engine:** Consumes `LSM6DSV16XTR` FIFO bursts and embedded SFLP/FSM outputs, combines them with `GT-TC024C` single-click, double-click, and press-and-hold states, and emits normalized gesture events (`FLICK_UP`, `FLICK_DOWN`, `FLICK_LEFT`, `FLICK_RIGHT`, `CIRCLE_CW`, `CIRCLE_CCW`, `SHUTTER_CLICK`).
- **Dual-Path Dispatch:** Every gesture event routes simultaneously to the **HOGP HID report mapper** (for immediate native OS control on Galaxy Tab S9 FE+ without the companion app running) and—if a client has enabled CCCD notifications—to **Vendor GATT `50480002`** for Kotlin Companion App / Chrome Web-BLE telemetry and custom macro execution.

### 4.2 3-Set Extended Advertising Scheduler

Using the `nRF54L15` SoftDevice Controller (`CONFIG_BT_EXT_ADV=y`, `CONFIG_BT_EXT_ADV_MAX_ADV_SET=3`), three independent advertising sets run concurrently with staggered intervals and separate random addresses:

| Adv Set | Purpose & Protocol | Connectable | Adv Interval (Active / Separated) | Address & Rotation Policy |
| :--- | :--- | :--- | :--- | :--- |
| **Set 0** | **BLE HOGP + Vendor GATT (`50480001`)** | Yes (`ADV_IND` / Ext) | `40 ms` (pairing/wake) → `250 ms` (idle) → paused when connected | Resolvable Private Address (RPA) via IRK |
| **Set 1** | **Apple Find My** (`0x004C` Offline Finding) | No (`NONCONN_IND`) | Disabled until provisioned; `2000 ms` when separated | Static random address derived from 28-byte P-224 pubkey (rotated every `15 min` / `24 h`) |
| **Set 2** | **Google Find Hub (FMDN)** (`0xFEAA` EID) | No (`NONCONN_IND`) | Disabled until provisioned; `2000 ms` when separated | Synchronized NRPA/RPA rotated every `1024 s` (`~17 min`) with EID |

**Scheduler Arbitration:** When Set 0 is connected to the Galaxy Tab S9 FE+ (owner present), Set 1 and Set 2 drop to low-duty nearby mode (or pause per owner-present state) to eliminate radio contention with `7.5–15 ms` HOGP connection intervals and conserve battery. On disconnect/timeout (`T_sep`), Set 1 and Set 2 automatically resume `2000 ms` interleaved beaconing.

---

## 5. Security & Privacy Architecture

1. **BLE LESC Bonding (HOGP & Vendor GATT):**
   - Enforces **LE Secure Connections (LESC)** (`CONFIG_BT_SMP=y`, `CONFIG_BT_SC_ONLY=y` for sensitive GATT writes) with ECDH P-256 key exchange.
   - All Vendor GATT write characteristics (`50480003` gesture map, `50480004` buzzer/LED, `50480006` beacon provisioning) require **encrypted, bonded links (`BT_GATT_PERM_WRITE_ENCRYPT`)**, blocking unauthorized nearby devices from triggering the buzzer, hijacking HID input, or overwriting tracking keys.
2. **Unprovisioned-by-Default Tracking Beacons:**
   - Out of the factory (and after factory reset), **Set 1 (Apple Find My) and Set 2 (Google FMDN) are strictly disabled** in RRAM. No tracking payload is transmitted until the owner provisions keys over an authenticated bonded `50480006` GATT session.
   - Provisioned seed keys are stored in protected `nRF54L15` RRAM (`PSA Crypto` / `CRACEN` hardware crypto engine) and never readable back over GATT.
3. **Cryptographic Key & MAC Rotation:**
   - **Apple Find My (Set 1):** Derives rolling P-224 ephemeral public keys on-chip via `CRACEN` and updates both the `0x004C` payload and the 6-byte advertising BD_ADDR atomically so passive observers cannot correlate transmissions across rotation epochs.
   - **Google Find Hub / FMDN (Set 2):** Computes rolling Ephemeral Identifiers (EIDs) on a `1024 s` epoch counter using AES-128 / SECP160R1 per the FMDN specification, rotating the Set 2 BD_ADDR synchronously at every epoch boundary.
4. **Anti-Stalking & Unwanted-Tracking Compliance:**
   - **Owner-Separated Audible Alert:** Supports unwanted-tracking chime playback on `MLT-5020` (`4 kHz` resonant bursts) when triggered by Apple/Google DULT unwanted-tracker protocols.
   - **Physical Kill / Factory Reset:** Holding `GT-TC024C` for `10 s` (confirmed by a distinct red RGB blink + `MLT-5020` double-chirp) immediately halts Set 1 and Set 2 advertising, erases all provisioned Find My / FMDN keys and BLE bonds from RRAM, and returns the pen to unprovisioned factory state.

---

## 6. Hardware Bring-Up & Factory Test Sequence

Execute tests strictly in order on every Rev A / production board before ultrasonic/snap-fit sealing inside the PA12 tailcap:

| Step | Test Stage | Equipment / Interface | Pass Criteria |
| :--- | :--- | :--- | :--- |
| **1** | **VBUS Charge & Protection Check** | `5.0 V` current-limited bench PSU (`100 mA` limit) on magnetic pogo dock | `MCP73831` enters CC/CV charge at programmed rate, terminates cleanly at `4.20 V ±1%`; `XB5353A` passes load current and trips cleanly on simulated OVP/UVLO/short. |
| **2** | **1.8 V Linear Rail & ADC Gate Check** | DMM + Oscilloscope + Spectrum Analyzer (or SDR) | `TPS7A0218PDBVR` output **`1.80 V ±1%`**, ripple `< 5 mVpp`, **zero discrete spurs in `500–660 kHz`**; `SiP32431` OFF leakage `< 10 nA`, ON voltage divider matches `VBAT` within `±15 mV`. |
| **3** | **SWD Flash & 32 MHz Clock Lock** | J-Link / nRF54L15-DK via pogo/SWD pads | SWD IDCODE recognized; Zephyr factory image flashed & verified; `TZ2002B` `32 MHz` HFXO starts cleanly (`< 1 ms`) with frequency offset `< ±20 ppm` (required for BLE `±50 ppm` spec). |
| **4** | **IMU, Button & Feedback Self-Test** | RTT / UART factory CLI | `LSM6DSV16XTR` I2C Mode 1 read returns **`WHO_AM_I = 0x70`**; 6-axis accel magnitude `1.00 g ±0.05 g` stationary; `GT-TC024C` triggers GPIO ISR; `MLT-5020` outputs crisp `4 kHz` chirp via `2x SI3134KDWA-TP`; `XL-1615RGBC-RF` cycles R/G/B cleanly. |
| **5** | **Chrome Web-BLE & HOGP Live Test** | Chrome Web-BLE dashboard + Galaxy Tab S9 FE+ | Pair/bond via LESC; verify live IMU/VBAT telemetry on Vendor GATT **`50480001..0006`**; verify native HOGP Air Action keycodes on Tab S9 FE+; confirm Set 1/Set 2 beacons remain **OFF** until provisioned. |
| **6** | **NanoVNA `Pulse W3008` RF & EMR Coexistence** | NanoVNA-H4 / LiteVNA-64 (choked `0.047"` coax) + Tab S9 FE+ digitizer | Inside PA12 tailcap (`2.8 mm` rear air gap, N35 magnets installed, held in writing grip): **$S_{11} \le -10\text{ dB}$ across `2400–2483.5 MHz`** (tune 0402 Pi/T if shifted). Confirm zero hover jitter, zero stroke offset, and clean side-button (`531.25 kHz`) / write (`562.50 kHz`) operation on Galaxy Tab S9 FE+ while BLE actively streams. |
