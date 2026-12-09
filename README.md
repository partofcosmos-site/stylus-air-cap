# S-Pen Phantom (`spen-phantom`)

A 3.76 g slip-on rear tailcap that gives the passive **Samsung Galaxy Tab S9 FE+ S Pen (`EJ-PX510`)** crowd-sourced tracking (**Apple Find My / OpenHaystack** + **Google Find Hub / FMDN**), 6-axis **Air Actions**, and a 75 dB **Find-Me buzzer** with zero modification to the pen and zero Wacom EMR interference.

Designed as an open-source hardware build for [Hack Club PHANTOM](https://phantom.hackclub.com/).

## Why This Exists

Samsung's Galaxy Tab S9 FE+ ships with a passive Wacom EMR S Pen (`EJ-PX510`) that has no battery, no Bluetooth radio, no Air Actions, and no way to locate it when misplaced. `spen-phantom` slides onto the rear 24 mm of the pen barrel using a compliant PA12 split-collet, keeping all electronics behind `z = 146.0 mm` (>80 dB magnetic isolation from the `531.25-593.75 kHz` EMR coil) and running on a 100% linear 1.8 V rail so no switching regulator ever pollutes the digitizer band.

| Feature | Stock `EJ-PX510` S Pen | With `spen-phantom` Tailcap |
| :--- | :--- | :--- |
| Wacom EMR Writing & Tilt | Native passive | Unchanged (>80 dB isolation, zero switching EMI) |
| Apple Find My / OpenHaystack | None | 28-byte P-224 rotating key (`0x004C`, 2 s interval) |
| Google Find Hub (FMDN) | None | 20-byte `SECP160R1` EID (`0xFEAA`, 2 s interval) |
| 6-Axis Air Actions | None | Flick Up/Down/Left/Right, Circle CW/CCW, 3 button gestures |
| Zero-Root Tab S9 FE+ Link | None | Native BLE HOGP + Kotlin Companion App (One UI 9) |
| Find-Me Acoustic Buzzer | None | 4 kHz `MLT-5020` (75 dB) + RSSI Kalman proximity radar |
| Added Mass | 8.7 g stock | +3.76 g PA12 MJF (12.46 g total, lighter than Apple Pencil Pro) |
| Battery Runtime (`401015` 40 mAh) | N/A | ~70.9 days Lost Mode / ~12.4 days daily student use |

## Key Hardware Specifications

- **MCU / Radio:** Nordic `nRF54L15-QFAA-R` (QFN48, 6x6 mm, `C42458750`) running Zephyr RTOS / NCS v3.3+ with 3 concurrent Extended Advertising sets.
- **6-Axis IMU:** ST `LSM6DSV16XTR` (`C5267406`, Mode 1 I2C `0x6A`, 10.5 uA Adaptive Self-Configuration wake-on-motion, SFLP Game Rotation Vector; marked `DNP` for JLCPCB Economic PCBA hand-reflow).
- **1.8 V Zero-EMI Power Chain:** `MCP73831T-2ACI/OT` (`C424093`, 20 mA CC charge via 49.9 kOhm, open-drain alt `MCP73832` `C38066`) + `XB5353A` (`C80628`) protector + `TPS7A0218PDBVR` (`C3748843`, 25 nA Iq linear LDO) + `SIP32431DR3-T1GE3` (`C141606`) switched SAADC divider (`100 kOhm / 51 kOhm / 1 nF C0G` `C53547`).
- **RF & PCB:** 4-layer 0.8 mm `JLC04081H-7628` (`8.0 x 30.0 mm`), `Pulse W3008` (`C581402`) chip antenna with `4.00 x 4.25 mm` 4-layer keepout and `0.31 mm` 50 Ohm CPWG feedline.
- **Actuators & Interface:** `MLT-5020` (`C94598`) 4 kHz buzzer + `XL-1615RGBC-RF` (`C965840`) RGB LED driven by 2x `SI3134KDWA-TP` (`C3290118`, guaranteed 1.8 V gate drive) + `GT-TC024C-H0060-L1` (`C778128`) tactile button + flush 4-pad magnetic pogo dock (`VBUS`, `GND`, `SWDIO`, `SWDCLK`).

## Repository Structure

```text
spen-phantom/
├── bom.csv                             # Hack Club PHANTOM root BOM (India-safe, ~$55 USD)
├── hardware/                           # KiCad 10 project, schematic, 4-layer PCB
├── production/                         # JLCPCB Economic PCBA Gerbers, BOM, CPL, DNP list
├── firmware/                           # Zephyr RTOS / NCS v3.3+ C11 firmware + host unit tests
├── cad/                                # Parametric OpenSCAD tailcap/endcap + exported STLs & renders
├── android-companion/                  # Zero-root Kotlin + Jetpack Compose app for Tab S9 FE+
├── tools/                              # Offline Chrome Web-BLE verifier, key provisioner, power sim
└── docs/                               # Engineering PDF report, schematics, specs, PHANTOM guide
```

## Documentation & Visual Previews

- [Engineering Report (PDF)](docs/SPen_Phantom_Engineering_Report.pdf)
- [KiCad Schematic Preview (PDF)](docs/schematic_preview.pdf)
- [4-Layer PCB Top SVG](docs/pcb_top.svg) | [Bottom SVG](docs/pcb_bottom.svg)
- [Cutaway 3D Render](cad/renders/assembly_cutaway.png) | [Exploded 3D Render](cad/renders/assembly_exploded.png)
- [System Architecture](docs/SYSTEM_ARCHITECTURE.md) | [Pinout & Schematic Spec](docs/PINOUT_AND_SCHEMATIC_SPEC.md) | [RF & EMR Isolation](docs/RF_AND_EMR_ISOLATION.md)
- [Power Budget](docs/POWER_BUDGET.md) | [GATT & HOGP Protocol](docs/GATT_PROTOCOL.md) | [Assembly & Bring-Up](docs/ASSEMBLY_AND_BRINGUP.md)

## Quick Start

1. **Fabricate PCB:** Upload `production/gerbers.zip`, `production/bom.csv`, and `production/cpl.csv` to JLCPCB as 4-layer `0.8 mm` `JLC04081H-7628` Economic PCBA (single-sided top assembly). Order `LSM6DSV16XTR` (`C5267406`) separately and hand-reflow `U6`.
2. **3D Print Enclosure:** Print `cad/stl/spen_phantom_tailcap.stl` and `cad/stl/spen_phantom_endcap.stl` in PA12 MJF (3Ding India / JLCPCB 3D) or fine-nozzle FDM (Hack Club Print Legion).
3. **Build & Flash Firmware:** Follow [firmware/README_FIRMWARE.md](firmware/README_FIRMWARE.md) to build with NCS v3.3+ (`west build -b nrf54l15dk/nrf54l15/cpuapp`) and flash over the 4-pad magnetic SWD pogo dock. Run host C11 unit tests via `python firmware/tests/run_host_tests.py`.
4. **Verify Over Chrome Web-BLE:** Open `tools/spen_phantom_verify.html` in Chrome (supports both live hardware and built-in Simulated Demo Mode) to verify IMU telemetry, test the 4 kHz buzzer, and provision your Apple Find My 28-byte key and Google FHN 20-byte EID.
5. **Install Companion App:** Open `android-companion/` in Android Studio and install on your Galaxy Tab S9 FE+ (`SM-X610`, One UI 9). No root required.

## Hack Club PHANTOM Integrity

Per Hack Club PHANTOM guidelines, this repository does **not** include an AI-generated `JOURNAL.md`. Use [docs/JOURNAL_TEMPLATE.md](docs/JOURNAL_TEMPLATE.md) to record your real build sessions, photos, and Lookout/Hackatime hours as you assemble and test the hardware. See [docs/HACKCLUB_PHANTOM_GUIDE.md](docs/HACKCLUB_PHANTOM_GUIDE.md) for India HCB card sourcing rules.

## License

MIT License. See [LICENSE](LICENSE).
