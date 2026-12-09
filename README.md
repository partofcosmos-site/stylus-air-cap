# AirCap (`stylus-air-cap`)

**Universal BLE Tracker & 6-Axis Air Actions Tailcap for Passive Non-Bluetooth Styli** (designed for the Samsung Galaxy Tab S9 FE / S9 FE+ S Pen `EJ-PX510`, and adaptable via its parametric OpenSCAD collet to any passive Wacom EMR stylus or slim cylindrical device without built-in Bluetooth).

> **AI Disclosure:** This entire repository (architecture, KiCad 10 schematic & 4-layer PCB, Zephyr RTOS C11 firmware, parametric OpenSCAD enclosure, Kotlin Android companion app, Web-BLE verifier, and engineering documentation) was created using AI-assisted engineering (Gemini + automated local verification toolchains).

![Cutaway 3D Assembly](cad/renders/assembly_cutaway.png)
![Exploded 3D Assembly](cad/renders/assembly_exploded.png)

## Why This Exists

Passive Wacom EMR styli like the Samsung Galaxy Tab S9 FE / S9 FE+ S Pen (`EJ-PX510`) have no battery, no Bluetooth radio, no Air Actions, and no way to locate them when lost. **AirCap (`stylus-air-cap`)** is a 3.76 g slip-on PA12 rear tailcap that adds **Apple Find My / OpenHaystack**, **Google Find Hub (FMDN)**, 6-axis **Air Actions**, and a 75 dB **Find-Me buzzer** with zero modification to the stylus and zero Wacom EMR interference.

Its compliant 3-finger PA12 split-collet slips onto the rear 24 mm of the pen barrel, keeping all electronics behind `z = 146.0 mm` (>80 dB magnetic isolation from the `531.25–593.75 kHz` EMR coil) and running on a 100% linear 1.8 V rail so no switching regulator ever pollutes the digitizer band. Changing the parametric barrel diameter in `cad/spen_phantom_tailcap.scad` adapts the same electronics module to other passive non-Bluetooth styli or slim devices.

| Feature | Stock Passive Stylus (`EJ-PX510`) | With AirCap (`stylus-air-cap`) |
| :--- | :--- | :--- |
| Wacom EMR Writing & Tilt | Native passive | Unchanged (>80 dB isolation, zero switching EMI) |
| Apple Find My / OpenHaystack | None | 28-byte P-224 rotating key (`0x004C`, 2 s interval) |
| Google Find Hub (FMDN) | None | 20-byte `SECP160R1` EID (`0xFEAA`, 2 s interval) |
| 6-Axis Air Actions | None | Flick Up/Down/Left/Right, Circle CW/CCW, 3 button gestures |
| Zero-Root Android Link | None | Native BLE HOGP + Kotlin Companion App (One UI 9) |
| Find-Me Acoustic Buzzer | None | 4 kHz `MLT-5020` (75 dB) + RSSI Kalman proximity radar |
| Added Mass | 8.7 g stock | +3.76 g PA12 MJF (12.46 g total) |
| Battery Runtime (`401015` 40 mAh) | N/A | ~70.9 days Lost Mode / ~12.4 days daily use |

## Key Hardware Specifications

- **MCU / Radio:** Nordic `nRF54L15-QFAA-R` (QFN48, 6x6 mm, `C42458750`) running Zephyr RTOS / NCS v3.3+ with 3 concurrent Extended Advertising sets.
- **6-Axis IMU:** ST `LSM6DSV16XTR` (`C5267406`, Mode 1 I2C `0x6A`, 10.5 uA Adaptive Self-Configuration wake-on-motion, SFLP Game Rotation Vector; marked `DNP` for JLCPCB Economic PCBA hand-reflow).
- **1.8 V Zero-EMI Power Chain:** `MCP73832T-2ACI/OT` (`C38066`, open-drain STAT safe for 1.8 V `P1.05` / Nordic Errata [100]) + `XB5353A` (`C80628`) protector + `TPS7A0218PDBVR` (`C3748843`, 25 nA Iq linear LDO) + `SIP32431DR3-T1GE3` (`C141606`) switched SAADC divider (`100 kOhm / 51 kOhm / 1 nF C0G` `C53547`).
- **RF & PCB:** 4-layer 0.8 mm `JLC04081H-7628` (`8.0 x 30.0 mm`), `Pulse W3008` (`C581402`) chip antenna with `4.00 x 4.25 mm` 4-layer keepout, `0.31 mm` 50 Ohm CPWG feedline, `BLM15PD121SN1D` (`C76891`) ferrite bead, and `0R` (`C17168`) RF thru jumper (`C1`/`C2` DNP for VNA tuning).
- **Actuators & Interface:** `MLT-5020` (`C94598`) 4 kHz buzzer + `XL-1615RGBC-RF` (`C965840`) RGB LED driven by 2x `SI3134KDWA-TP` (`C3290118`, guaranteed 1.8 V gate drive) + `GT-TC024C-H0060-L1` (`C778128`) tactile button + flush 4-pad magnetic pogo dock (`VBUS`, `GND`, `SWDIO`, `SWDCLK`).

## Visual Previews & Documentation

- **3D Renders:** [Cutaway Assembly](cad/renders/assembly_cutaway.png) | [Exploded Assembly](cad/renders/assembly_exploded.png) | [Tailcap Iso](cad/renders/tailcap_iso.png) | [Endcap Iso](cad/renders/endcap_iso.png)
- **PCB & Schematics:** [Engineering Report (PDF)](docs/SPen_Phantom_Engineering_Report.pdf) | [KiCad Schematic (PDF)](docs/schematic_preview.pdf) | [4-Layer PCB Top SVG](docs/pcb_top.svg) | [Bottom SVG](docs/pcb_bottom.svg)
- **Engineering Specs:** [System Architecture](docs/SYSTEM_ARCHITECTURE.md) | [Pinout & Schematic Spec](docs/PINOUT_AND_SCHEMATIC_SPEC.md) | [RF & EMR Isolation](docs/RF_AND_EMR_ISOLATION.md) | [Power Budget](docs/POWER_BUDGET.md) | [GATT & HOGP Protocol](docs/GATT_PROTOCOL.md) | [Assembly & Bring-Up](docs/ASSEMBLY_AND_BRINGUP.md)

## Quick Start

1. **Fabricate PCB:** Upload `production/gerbers.zip`, `production/bom.csv`, and `production/cpl.csv` to JLCPCB as 4-layer `0.8 mm` `JLC04081H-7628` Economic PCBA (single-sided top assembly). Order `LSM6DSV16XTR` (`C5267406`) separately and hand-reflow `U6`.
2. **3D Print Enclosure:** Print `cad/stl/spen_phantom_tailcap.stl` and `cad/stl/spen_phantom_endcap.stl` in PA12 nylon (avoid conductive/metallic filaments).
3. **Build & Flash Firmware:** Build `firmware/` with NCS v3.3+ (`west build -b nrf54l15dk/nrf54l15/cpuapp`) and flash over the 4-pad magnetic SWD pogo dock. Run host C11 unit tests via `python firmware/tests/run_host_tests.py` (24/24 passing).
4. **Verify Over Chrome Web-BLE:** Open `tools/spen_phantom_verify.html` in Chrome (live hardware or Simulated Demo Mode) to verify IMU telemetry, test the 4 kHz buzzer, and provision your Apple Find My 28-byte key and Google FHN 20-byte EID.
5. **Install Companion App:** Open `android-companion/` in Android Studio and install on your Galaxy Tab S9 FE+ (`SM-X610`, One UI 9). No root required.

## License

MIT License — see [LICENSE](LICENSE).
