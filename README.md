<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/partofcosmos-site/stylus-air-cap/main/.github/banner-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="https://raw.githubusercontent.com/partofcosmos-site/stylus-air-cap/main/.github/banner-light.svg">
  <img alt="stylus-air-cap: 3.76 g slip-on nRF54L15 tailcap for passive Wacom EMR styli." src="https://raw.githubusercontent.com/partofcosmos-site/stylus-air-cap/main/.github/banner-light.svg" width="100%">
</picture>

# AirCap (`stylus-air-cap`)

Passive styli like the Samsung Galaxy Tab S9 FE+ S Pen (`EJ-PX510`) have no battery and no Bluetooth. You cannot use Air Actions. If you drop it somewhere, there is no way to track it or make it ring.

AirCap fixes that without opening or cutting the pen. It is a 3.76 g slip-on rear tailcap that grips the back 24 mm of the barrel. Inside, you get Apple Find My, Google Find Hub, 6-axis Air Actions, and a 75 dB buzzer. Because the OpenSCAD collet is parametric, you can change the barrel diameter and fit it onto other passive Wacom EMR styli too.

> **Honest AI Disclosure:** I built this full repo using AI-assisted engineering (Gemini plus local KiCad 10, OpenSCAD, Clang, and Typst verification on my PC). Every build artifact in this repo was compiled and checked locally, not mocked up.

![Cutaway 3D Assembly](cad/renders/assembly_cutaway.png)
![Exploded 3D Assembly](cad/renders/assembly_exploded.png)

## Why It Does Not Break Wacom EMR Writing

The S Pen talks to the tablet over Wacom EMR at 531.25 to 593.75 kHz. A noisy switching buck converter or metal sitting near the tip will ruin pen accuracy.

So we kept all active electronics behind `z = 146.0 mm`, over 91 mm away from the pen's internal EMR coil. We also dropped switching bucks completely and used a 25 nA linear LDO (`TPS7A0218PDBVR`) on a clean 1.8 V rail. Zero switching noise in the digitizer band, and over 80 dB of magnetic isolation.

## What Is Inside

- **MCU:** Nordic `nRF54L15-QFAA-R` (`C42458750`) running Zephyr RTOS / NCS v3.3+. It interleaves three BLE advertising sets at once: connectable HID + Vendor GATT, Apple Find My (`0x004C`, 28-byte P-224 key), and Google Find Hub (`0xFEAA`, 20-byte EID).
- **6-Axis IMU:** ST `LSM6DSV16XTR` (`C5267406`) on I2C `0x6A` with 10.5 uA wake-on-motion. Left DNP on the JLCPCB Economic PCBA file so you hand-reflow one chip and keep assembly cheap.
- **Power:** `MCP73832T-2ACI/OT` (`C38066`, open-drain STAT so it stays safe on 1.8 V `P1.05`), `XB5353A` protector (`C80628`), `TPS7A0218PDBVR` LDO (`C3748843`), and a `401015` 40 mAh LiPo. Gives ~12.4 days of daily use or ~70.9 days in pure Lost Mode.
- **RF & PCB:** 4-layer 0.8 mm `JLC04081H-7628` board (`8.0 x 30.0 mm`) with a `Pulse W3008` chip antenna (`C581402`), 4-layer keepout, and 0.31 mm 50 Ohm feedline. Verified at 0 ERC errors, 0 DRC errors, and 0 unconnected nets in KiCad 10.0.5.
- **Buzzer, LED & Dock:** `MLT-5020` 4 kHz buzzer (`C94598`), `XL-1615RGBC-RF` LED (`C965840`), two `SI3134KDWA-TP` MOSFETs (`C3290118`), `GT-TC024C` side button, and a 4-pad magnetic pogo dock (`VBUS`, `GND`, `SWDIO`, `SWDCLK`).

## Files & Visual Previews

- **3D Renders:** [Cutaway](cad/renders/assembly_cutaway.png) | [Exploded](cad/renders/assembly_exploded.png) | [Tailcap Iso](cad/renders/tailcap_iso.png) | [Endcap Iso](cad/renders/endcap_iso.png)
- **PCB & Report:** [Engineering Report (PDF)](docs/SPen_Phantom_Engineering_Report.pdf) | [KiCad Schematic (PDF)](docs/schematic_preview.pdf) | [PCB Top SVG](docs/pcb_top.svg) | [PCB Bottom SVG](docs/pcb_bottom.svg)
- **Specs:** [System Architecture](docs/SYSTEM_ARCHITECTURE.md) | [Pinout & Schematic](docs/PINOUT_AND_SCHEMATIC_SPEC.md) | [RF & EMR Isolation](docs/RF_AND_EMR_ISOLATION.md) | [Power Budget](docs/POWER_BUDGET.md) | [GATT Protocol](docs/GATT_PROTOCOL.md) | [Bring-Up](docs/ASSEMBLY_AND_BRINGUP.md)

## How to Build and Test It

1. **Order the PCB:** Upload `production/gerbers.zip`, `production/bom.csv`, and `production/cpl.csv` to JLCPCB as 4-layer 0.8 mm `JLC04081H-7628` Economic Top-Side PCBA. Order `LSM6DSV16XTR` separately and hot-air reflow `U6`.
2. **Print the Shell:** Print `cad/stl/spen_phantom_tailcap.stl` and `cad/stl/spen_phantom_endcap.stl` in PA12 nylon. Do not use carbon-fiber or metallic filament or you will detune the 2.4 GHz antenna.
3. **Flash and Verify:** Build `firmware/` with NCS v3.3+ and flash through the 4-pad magnetic SWD dock. Host C11 gesture tests pass 24/24 via `python firmware/tests/run_host_tests.py`. Open `tools/spen_phantom_verify.html` in Chrome to test IMU events, ring the buzzer, and load your own Find My / Find Hub keys.
4. **Pair on Android:** Build `android-companion/` and install on your Galaxy Tab S9 FE+. No root required.

MIT License — see [LICENSE](LICENSE).
