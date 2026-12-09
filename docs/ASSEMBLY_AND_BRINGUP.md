# S-Pen Phantom Bench Assembly & Hardware Bring-Up Procedure

**Document ID:** `docs/ASSEMBLY_AND_BRINGUP.md`  
**Board:** Rev A 4-Layer `JLC04081H-7628` (`8.0 x 30.0 x 0.8 mm`)  
**Date Anchor:** 2026-12-09  

## 1. Required Bench Tools

- Current-limited `5.0 V` bench power supply (`100 mA` current limit)
- Digital multimeter (DMM) + oscilloscope (optional SDR / spectrum analyzer for `500 - 660 kHz` noise check)
- Hotplate or hot-air rework station with low-temp Sn42/Bi58 or Sn63/Pb37 solder paste for `U6` (`LSM6DSV16XTR`)
- J-Link or `nRF54L15-DK` SWD programmer with 4-pin `2.54 mm` pogo clip
- NanoVNA-H4 or LiteVNA-64 + `0.047 in` semi-rigid coax pigtail with 3x Fair-Rite #43 choke beads
- Samsung Galaxy Tab S9 FE+ + stock `EJ-PX510` S Pen

## 2. Hand-Reflow & Sub-Assembly Sequence

1. **Inspect JLCPCB Board:** Visually verify `U1` (`nRF54L15-QFAA-R`), `U2` (`MCP73831`), `U3` (`XB5353A`), `U4` (`TPS7A0218PDBVR`), `AE1` (`Pulse W3008`), `FB1` (`C1017`), `C_ADC` (`C1588`), and `R_RF1` (`0 Ohm`, `C17168`) under magnification. Confirm zero solder bridges on the `B.Cu` pogo pads.
2. **Hand-Reflow `U6` (`LSM6DSV16XTR`):** Apply minimal solder paste to the LGA-14 pads, align pin 1 index dot, and reflow carefully without disturbing adjacent `0402` passives. Clean flux thoroughly with 99% IPA and dry completely.
3. **Solder `401015` 40 mAh LiPo:** Keep leads trimmed to `< 6 mm`, insulate exposed battery tabs with Kapton tape, and solder `BAT+` / `BAT-` after completing Step 1 of power-on bring-up.
4. **Install `2.0 x 1.0 mm` N35 Magnets:** Bond the two N35 alignment magnets into the tailcap pogo-dock pockets (`Z = 151.6 mm` and `Z = 162.9 mm`) with matching polarity to your charging cradle.

## 3. Six-Step Electrical & Firmware Bring-Up

Execute in strict order before closing the PA12 dome endcap:

1. **VBUS Charge & Protection Check:** Apply `5.0 V` (`100 mA` limit) to `J1` pogo pins 1 (`VBUS`) and 2 (`GND`). Verify `FB1` (`C1017`) drops `< 20 mV`, `MCP73831` regulates CC charge at `~50 mA` and terminates at `4.20 V +/-1%`, and `P1.05` (`CHG_STAT`) clamps cleanly to `<= 1.85 V` via the `10 kOhm` resistor and `1.8 V` clamp.
2. **1.80 V Linear Rail & EMR Quietness Check:** Measure `TPS7A0218PDBVR` output (`1.80 V +/-1%`, `< 5 mVpp` ripple). Confirm zero discrete switching spurs in `500 - 660 kHz`. Verify `SiP32431` OFF leakage (`< 10 nA`) and `VBAT_SENSE` (`P1.06` with `C1588` `1 nF` C0G) reads `VBAT / 2 +/-15 mV` when `P1.04` is high.
3. **SWD Flash & 32 MHz Crystal Lock:** Connect SWD (`J1` pads 3 & 4), verify `nRF54L15` IDCODE, flash Zephyr factory firmware, and verify `TZ2002B` `32 MHz` HFXO locks within `< +/-20 ppm`.
4. **IMU, Button & Feedback Self-Test:** Over RTT/UART CLI, verify `LSM6DSV16XTR` I2C address `0x6A` returns **`WHO_AM_I = 0x70`** and stationary accel magnitude `1.00 g +/-0.05 g`. Press `GT-TC024C` to verify GPIO ISR wake. Trigger `MLT-5020` `4 kHz` chirp (`CMD_BUZZER_RING`) and cycle `XL-1615RGBC-RF` R/G/B channels.
5. **Android Companion & Chrome Web-BLE Link Check:** Bond via BLE LESC, subscribe to `EVENT_TX` (`50480002`) and `STATUS` (`50480004`), confirm live `VBAT`/SOC/FW version, verify HOGP Air Actions on Galaxy Tab S9 FE+, and confirm Find My / FMDN beacons remain **OFF** until explicitly provisioned over `CONTROL_RX` (`50480005`).
6. **NanoVNA `Pulse W3008` Tuning & Wacom EMR Coexistence:** Slide the assembled PCB into the PA12 tailcap, snap on the PA12 rear dome endcap (`2.8 mm` air gap), and verify **`S11 <= -10 dB` across `2400 - 2483.5 MHz`** in writing grip. Slide onto `EJ-PX510` and write on Galaxy Tab S9 FE+ while BLE streams at `120 Hz` to confirm zero hover jitter, zero cursor offset, and crisp side-button (`531.25 kHz`) actuation.
