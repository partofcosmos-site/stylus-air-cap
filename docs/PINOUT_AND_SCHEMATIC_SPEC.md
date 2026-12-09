# S-Pen Phantom Pinout & Schematic Engineering Specification

**Document ID:** `docs/PINOUT_AND_SCHEMATIC_SPEC.md`  
**SoC:** Nordic Semiconductor `nRF54L15-QFAA-R` (QFN-48, 6x6 mm)  
**Hardware Revision:** Rev A (JLCPCB Economic PCBA + Hand-Reflow `U6`)  
**Date Anchor:** 2026-12-09  

## 1. Power Tree & Protection Architecture

1. **5 V VBUS Input & EMI Filtering (`J1` Pogo Pads -> `FB1`):**
   - `J1` (`B.Cu` 4-pad magnetic pogo dock, `Z = 152.0 - 162.5 mm`): Pin 1 `VBUS_5V`, Pin 2 `GND`, Pin 3 `SWDIO`, Pin 4 `SWCLK`.
   - **`FB1 = C1017`** (`0603` / `0402` `600 Ohm @ 100 MHz` ferrite bead) in series with `VBUS_5V` plus `1 uF` X5R ceramic decoupling suppresses USB/dock high-frequency noise before entering the charger.
2. **1S LiPo Linear Charger (`U2` = `MCP73831T-2ACI/OT`):**
   - `PROG` resistor set to `20 kOhm` (`I_CHG = 50 mA`, `1.25 C` safe limit for `401015` 40 mAh cell; adjustable to `33 kOhm` for `30 mA`).
   - Open-drain `STAT` output connects to `nRF54L15` **`P1.05` (`CHG_STAT`)** through a **`10 kOhm` series current-limiting resistor** with a **1.8 V Schottky/Zener clamp** (`+1V8` rail clamp diode) so `5 V` VBUS pull-up never exceeds the `1.8 V` VDDIO absolute maximum rating on `P1.05`.
3. **1S LiPo Protection (`U3` = `XB5353A`):**
   - Integrated overcharge (`4.30 V`), over-discharge (`2.40 V`), and overcurrent/short protection directly on `BAT+` / `BAT-` terminals of the `401015` (`40 mAh`) cell.
4. **1.80 V Linear System Rail (`U4` = `TPS7A0218PDBVR`):**
   - Pure linear regulator (`1.80 V` fixed, `25 nA` quiescent current, `200 mA` peak) with `1 uF` X5R input and output capacitors. Zero switching harmonics in the `531.25 - 593.75 kHz` Wacom EMR band.
5. **Gated VBAT SAADC Divider (`U5` = `SiP32431` + `C1588`):**
   - `SiP32431` ultra-low-leakage load switch (`< 10 nA` OFF) controlled by `P1.04` (`VBAT_EN`) gates a `100 kOhm / 100 kOhm` `1%` resistor divider (`VBAT / 2`) into `P1.06` (`AIN2` / `VBAT_SENSE`).
   - **`C_ADC = C1588` (`1 nF` 0402 C0G/NP0)** placed directly at `P1.06` (`VBAT_SENSE`) provides a low-impedance charge reservoir for the `nRF54L15` SAADC sample-and-hold capacitor (`10 us` acquisition window) and rolls off RF pickup.

## 2. `nRF54L15-QFAA-R` Master Pinout Table

| `nRF54L15` Pin | Signal Name | Direction / Type | Connected Component & Function |
| :--- | :--- | :--- | :--- |
| `P0.00` | `I2C_SDA` | Bi-dir OD (400 kHz) | `U6` (`LSM6DSV16XTR`) Mode 1 I2C SDA (`4.7 kOhm` pull-up to `+1V8`) |
| `P0.01` | `I2C_SCL` | Output OD (400 kHz) | `U6` (`LSM6DSV16XTR`) Mode 1 I2C SCL (`4.7 kOhm` pull-up to `+1V8`) |
| `P0.02` | `IMU_INT1` | Input (GPIO Wake) | `U6` `INT1` (Wake-on-Motion / SFLP / FIFO watermark ISR) |
| `P0.03` | `IMU_INT2` | Input (GPIO Wake) | `U6` `INT2` (FSM / MLC Air Action gesture interrupt ISR) |
| `P0.04` | `BTN_N` | Input (Pull-Up Wake) | `SW1` (`GT-TC024C`) active-low tactile button (System ON/OFF wake + 10 s reset) |
| `P1.00` | `BUZ_PWM_P` | PWM Output (4 kHz) | `Q1A` (`SI3134KDWA-TP`) differential piezo half-bridge phase A |
| `P1.01` | `BUZ_PWM_N` | PWM Output (4 kHz inv) | `Q1B` (`SI3134KDWA-TP`) differential piezo half-bridge phase B |
| `P1.02` | `LED_R` | PWM / Open-Drain | `D1` (`XL-1615RGBC-RF`) Red cathode (`220 Ohm` series) |
| `P1.03` | `LED_G` | PWM / Open-Drain | `D1` (`XL-1615RGBC-RF`) Green cathode (`150 Ohm` series) |
| `P1.07` | `LED_B` | PWM / Open-Drain | `D1` (`XL-1615RGBC-RF`) Blue cathode (`150 Ohm` series) |
| `P1.04` | `VBAT_EN` | Output (Active High) | `U5` (`SiP32431`) load-switch enable for gated SAADC read |
| `P1.05` | `CHG_STAT` | Input (10 kOhm + 1.8V clamp) | `U2` (`MCP73831`) `STAT` charge status (`LOW` = charging) |
| `P1.06` | `VBAT_SENSE` | Analog In (`AIN2`) | Gated `VBAT/2` node filtered by `1 nF` C0G `C1588` |
| `XC1 / XC2` | `HFXO_32M` | Crystal | `Y1` (`TZ2002B`, `32.000 MHz`, `<= 10 ppm`, internal load caps tuned) |
| `Pin 31` | `ANT` | 50 Ohm RF | 50 Ohm CPWG (`W=0.31 mm`, `G=0.20 mm`) -> 0402 Pi/T (`C17168`) -> `AE1` (`Pulse W3008`) |
| `SWDIO / SWCLK` | `SWD` | Debug / Flash | Routed to `J1` `B.Cu` pogo pads 3 & 4 (`100 kOhm` ESD/pull hygiene) |

## 3. Sensing & Feedback Subsystems

- **6-Axis IMU (`U6` = `LSM6DSV16XTR`, Hand-Reflow LGA-14):**
  - Configured in **Mode 1 I2C** (`CS` tied to `+1V8`, `SDO/SA0` tied to `GND` -> 7-bit I2C address `0x6A`, `WHO_AM_I = 0x70`).
  - Both `VDD` and `VDDIO` powered from `+1V8` with local `100 nF` X5R decoupling capacitors.
  - Embedded Adaptive Self-Configuration (ASC) + Finite State Machine (FSM) keeps average IMU current at `~9 uA` in wake-on-motion idle and switches automatically to `120 Hz` on pen pickup.
- **Acoustic Find-Me Piezo Driver (`2x SI3134KDWA-TP` -> `MLT-5020`):**
  - Dual N-channel MOSFETs driven in antiphase at `4.000 kHz` (resonant peak of `MLT-5020`) from `VBAT` with `1 kOhm` pull-up/discharge resistors, doubling peak-to-peak voltage swing across the piezo for audible recovery inside backpacks or couch cushions.
  - Firmware enforces a low-battery inhibit below `3.50 V` (`buzzerInhibited = true` in `STATUS` packet) so acoustic ringing never trips `XB5353A` UVLO.
- **RGB Status LED (`D1` = `XL-1615RGBC-RF`, `1.6 x 1.5 mm`):**
  - Common anode tied to `+1V8`; R/G/B cathodes driven via `P1.02`, `P1.03`, `P1.07` PWM channels for low-duty (<5%) breathing and diagnostic blinks.

## 4. Key Bill of Materials Reference (JLCPCB Economic PCBA)

| RefDes | Part Number | LCSC PN | Assembly Tier | Role |
| :--- | :--- | :--- | :--- | :--- |
| `U1` | `nRF54L15-QFAA-R` | `C22408935` | Extended | Cortex-M33 + BLE 5.4 SoC |
| `U2` | `MCP73831T-2ACI/OT` | `C424093` | Extended | 1S LiPo linear charger |
| `U3` | `XB5353A` | `C2681585` | Extended | 1S LiPo protection IC |
| `U4` | `TPS7A0218PDBVR` | `C2843699` | Extended | 1.80 V `25 nA` linear LDO |
| `U5` | `SiP32431DR3-T1GE3` | `C439120` | Extended | Gated VBAT ADC load switch |
| `U6` | `LSM6DSV16XTR` | Hand-Reflow | DNP (Hand) | 6-axis IMU (`WHO_AM_I=0x70`) |
| `Y1` | `TZ2002B` (`32 MHz`) | `C2847952` | Extended | 32 MHz BLE HFXO |
| `AE1` | `Pulse W3008` | `C581402` | Extended | 2.4 GHz ceramic chip antenna |
| `R_RF1` | `0402WGF0000TCE` (`0 Ohm`) | `C17168` | Basic | Rev A RF Pi/T series jumper |
| `FB1` | `GZ1005D601TF` (`600 Ohm`) | `C1017` | Basic | VBUS ferrite bead filter |
| `C_ADC` | `0402CG102J500NT` (`1 nF` C0G) | `C1588` | Basic | SAADC `VBAT_SENSE` filter cap |
| `Q1, Q2` | `SI3134KDWA-TP` | `C2891519` | Extended | Differential piezo MOSFET pair |
| `LS1` | `MLT-5020` (`4 kHz`) | `C95297` | Extended | SMD piezo buzzer |
| `D1` | `XL-1615RGBC-RF` | `C5349953` | Extended | 1.6x1.5 mm RGB status LED |
| `SW1` | `GT-TC024C` | `C2936178` | Extended | Tactile tailcap button |
