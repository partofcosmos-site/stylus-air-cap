<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/partofcosmos-site/stylus-air-cap/main/.github/banner-dark.svg?v=2">
    <source media="(prefers-color-scheme: light)" srcset="https://raw.githubusercontent.com/partofcosmos-site/stylus-air-cap/main/.github/banner-light.svg?v=2">
    <img alt="AirCap (stylus-air-cap): 3.76 g slip-on nRF54L15 tailcap for passive Wacom EMR styli" src="https://raw.githubusercontent.com/partofcosmos-site/stylus-air-cap/main/.github/banner-light.svg?v=2" width="100%">
  </picture>
</p>

<p align="center">
  <samp>
    <a href="docs/SPen_Phantom_Engineering_Report.pdf">Engineering Report (PDF)</a> &nbsp;·&nbsp;
    <a href="docs/schematic_preview.pdf">KiCad Schematic</a> &nbsp;·&nbsp;
    <a href="https://www.hardlabs.io/boards/partofcosmos-site--stylus-air-cap">HardLabs Board</a> &nbsp;·&nbsp;
    <a href="firmware/README_FIRMWARE.md">Firmware</a> &nbsp;·&nbsp;
    <a href="android-companion/README.md">Android App</a>
  </samp>
</p>

Passive Wacom EMR styli like the Samsung Galaxy Tab S9 FE+ S Pen (`EJ-PX510`) have no battery and no radio. You cannot trigger Air Actions, and if the pen slips out of a bag there is no way to locate it or make it ring.

AirCap is a **3.76 g** slip-on rear tailcap that grips the back 24 mm of the barrel without cutting or opening the pen. Inside an `8.0 x 30.0 mm` 4-layer board, it packs Apple Find My (`0x004C`), Google Find Hub (`0xFEAA`), 6-axis Air Actions, and a 75 dB piezo buzzer. The OpenSCAD collet is parametric, so changing the barrel diameter adapts it to other passive EMR styli.

## Hardware Views

<table>
  <tr>
    <td width="50%" align="center"><img src="cad/renders/assembly_cutaway.png" alt="Cutaway 3D Assembly" width="100%"><br/><sub>Cutaway 3D assembly (PA12 collet + 4L PCB + 401015 LiPo)</sub></td>
    <td width="50%" align="center"><img src="cad/renders/assembly_exploded.png" alt="Exploded 3D Assembly" width="100%"><br/><sub>Exploded mechanical stack (parametric OpenSCAD)</sub></td>
  </tr>
  <tr>
    <td width="50%" align="center"><img src="docs/pcb_top.svg" alt="4-Layer PCB Top" width="100%"><br/><sub>4-layer KiCad 10 PCB top (`JLC04081H-7628`)</sub></td>
    <td width="50%" align="center"><img src="docs/pcb_bottom.svg" alt="4-Layer PCB Bottom" width="100%"><br/><sub>4-layer KiCad 10 PCB bottom (pogo dock + keepout)</sub></td>
  </tr>
</table>

## Hardware Specifications

| Subsystem | Part / Value | Key Engineering Detail |
| :--- | :--- | :--- |
| **SoC & Radio** | `nRF54L15-QFAA-R` (`C42458750`) | 128 MHz Cortex-M33, Zephyr / NCS v3.3+, 3 interleaved BLE advertising sets |
| **6-Axis IMU** | `LSM6DSV16XTR` (`C5267406`) | I2C `0x6A`, 10.5 uA wake-on-motion, left DNP on JLCPCB Economic PCBA |
| **RF & Stackup** | `Pulse W3008` (`C581402`) | 4-layer 0.8 mm `JLC04081H-7628` (`8.0 x 30.0 mm`), 0.31 mm 50 Ohm feedline |
| **Power Rail** | `TPS7A0218PDBVR` + 40 mAh `401015` | 25 nA linear LDO (zero buck noise), ~12.4 d active / ~70.9 d Lost Mode |
| **Charging & Prot.** | `MCP73832T-2ACI/OT` + `XB5353A` | Open-drain STAT safe on 1.8 V `P1.05`, LiPo over-discharge protection |
| **Alerts & Dock** | `MLT-5020` + `XL-1615RGBC-RF` | 4 kHz 75 dB buzzer, RGB LED, `GT-TC024C` side button, 4-pad magnetic SWD dock |
| **Verification** | KiCad 10.0.5 + Host C11 | 0 ERC errors, 0 DRC errors, 0 unconnected nets, 24/24 gesture tests passing |

## Why It Does Not Break Wacom EMR Writing

The S Pen talks to the tablet digitizer over Wacom EMR at 531.25 to 593.75 kHz. A noisy switching buck converter or metal sitting near the tip degrades cursor tracking and tilt accuracy.

AirCap keeps all active electronics behind `z = 146.0 mm`, over 91 mm away from the pen's internal EMR coil, and drops switching regulators completely in favor of a 25 nA linear LDO (`TPS7A0218PDBVR`) on a 1.8 V rail. That yields zero switching harmonics in the digitizer band and over 80 dB of magnetic isolation. Full measurements and field calculations are in [docs/RF_AND_EMR_ISOLATION.md](docs/RF_AND_EMR_ISOLATION.md).

## Build, Flash, and Verify

1. **Fabricate the PCB:** Upload `production/gerbers.zip`, `production/bom.csv`, and `production/cpl.csv` to JLCPCB as 4-layer 0.8 mm `JLC04081H-7628` Economic Top-Side PCBA. Order `LSM6DSV16XTR` separately and hot-air reflow `U6` to keep assembly fees low.
2. **Print the Enclosure:** Print `cad/stl/spen_phantom_tailcap.stl` and `cad/stl/spen_phantom_endcap.stl` in PA12 nylon. Avoid carbon-fiber or metallic filaments, which detune the 2.4 GHz `W3008` antenna.
3. **Build & Flash Firmware:** Compile `firmware/` with Nordic nRF Connect SDK v3.3+ and flash via the 4-pad magnetic pogo dock (`VBUS`, `GND`, `SWDIO`, `SWDCLK`). Run host unit tests and open the Web Bluetooth verifier:
   ```bash
   python firmware/tests/run_host_tests.py
   ```
   Open `tools/spen_phantom_verify.html` in Chrome to inspect live IMU events, ring the buzzer, and provision your own Find My (28-byte P-224) and Find Hub (20-byte EID) keys.
4. **Install Android Companion:** Build `android-companion/` in Android Studio and install on a Galaxy Tab S9 FE+ (or any Android 11+ device). No root required.

## Repository Layout

| Directory | Contents |
| :--- | :--- |
| `hardware/` | Native KiCad 10 schematic (`spen-phantom.kicad_sch`) and 4-layer layout (`spen-phantom.kicad_pcb`) |
| `production/` | Ready-to-order `gerbers.zip`, `bom.csv`, `bom_hand_reflow_dnp.csv`, and `cpl.csv` |
| `cad/` | Parametric OpenSCAD sources, printable `.stl` meshes, and assembly renders |
| `firmware/` | Zephyr RTOS / nRF54L15 C source (3-set BLE adv, IMU, HID Air Actions, GATT) + C11 host tests |
| `android-companion/` | Rootless Kotlin app (`SPenBleService`, `RssiKalmanRadar`, `AirActionsAccessibilityService`) |
| `docs/` | Engineering report (Typst + PDF), schematic PDF, DRC/ERC JSON, power budget, and bring-up guide |
| `tools/` | `power_sim.py`, `provision_keys.py`, and Web Bluetooth verifier (`spen_phantom_verify.html`) |

> **Build Provenance:** Developed with AI-assisted iteration and compiled/verified locally using KiCad 10.0.5, OpenSCAD, Clang, and Typst. Every Gerber, STL, schematic PDF, and test output in this repository was generated and checked locally.

Licensed under the [MIT License](LICENSE).
