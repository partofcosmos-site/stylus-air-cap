# Hack Club Hardware Build & Submission Guide: S-Pen Phantom

**Document ID:** `docs/HACKCLUB_PHANTOM_GUIDE.md`  
**Project:** `spen-phantom` (Active Slip-On Rear Tailcap for Samsung Galaxy Tab S9 FE+ S Pen `EJ-PX510`)  
**Date Anchor:** 2026-12-09  

## 1. Repository Readiness Checklist

Before submitting to Hack Club Hardware (Highway / Blueprint / YSWS grants), verify that every deliverable in `spen-phantom/` is present and freshly regenerated:

- **Schematic & PCB (`hardware/`):** KiCad 10 project, 4-layer `0.8 mm` `JLC04081H-7628` PCB (`8.0 x 30.0 mm`), verified `docs/drc_report.json` with zero unconnected nets and zero clearance violations.
- **Manufacturing Package (`production/`):** `gerbers.zip`, `bom.csv`, and `cpl.csv` ready for one-click upload to JLCPCB Economic PCBA (single-sided top SMT + hand-reflow `U6` `LSM6DSV16XTR`).
- **3D Mechanical CAD (`cad/`):** Parametric OpenSCAD files (`spen_phantom_tailcap.scad`, `spen_phantom_endcap.scad`, `spen_phantom_assembly.scad`) plus exported STLs ready for SLS PA12 nylon printing.
- **Firmware (`firmware/`):** Zephyr RTOS / nRF Connect SDK (`nRF54L15-QFAA-R`) project supporting HOGP, Vendor GATT (`50480001..0006`), and 3-Set Extended Advertising (unprovisioned by default).
- **Host Companion (`android-companion/` & Web-BLE):** Compilable Kotlin Jetpack Compose Android app + Chrome Web-BLE diagnostic dashboard.
- **Engineering Journal (`JOURNAL.md`):** Written strictly in your own words using `docs/JOURNAL_TEMPLATE.md` as you design, solder, measure, and test the real hardware.

## 2. JLCPCB Ordering Instructions (Economic PCBA)

1. Upload `production/gerbers.zip` to JLCPCB and select:
   - **Layers:** `4`
   - **Thickness:** `0.8 mm`
   - **Impedance Control:** `Yes`, Stackup **`JLC04081H-7628`**
   - **Surface Finish:** `ENIG-RoHS` (recommended for the 4-pad `B.Cu` magnetic pogo dock contacts)
   - **PCB Assembly:** `Economic`, **Top Side Only**, `Confirm Parts Placement = Yes`
2. Upload `production/bom.csv` and `production/cpl.csv`.
3. Confirm `U6` (`LSM6DSV16XTR`) is marked **Do Not Place (DNP)** for hand-reflow on your bench with a hot-air station or hotplate, and verify `AE1` (`Pulse W3008`, `C581402`) and `R_RF1` (`0 Ohm`, `C17168`) are aligned correctly in the JLCPCB 3D placement viewer.

## 3. SLS PA12 3D Printing Notes

- Order `spen_phantom_tailcap.stl` and `spen_phantom_endcap.stl` in **SLS PA12 Nylon** (JLC3DP PA12 or equivalent) so the `0.55 mm` living hinge and `0.30 mm` snap-fit detent ring flex cleanly without brittle snapping.
- Do not use carbon-fiber-filled or metallic-pigment filaments: conductive fillers detune the `2.4 GHz` `Pulse W3008` antenna.

## 4. Safety & Privacy Verification

- Never ship or publish private Apple Find My keys or Google FMDN EIDs inside Git commits or firmware binaries.
- Verify that holding `GT-TC024C` for `10 s` wipes all provisioned keys from `nRF54L15` RRAM and disables Set 1 and Set 2 beacons.
