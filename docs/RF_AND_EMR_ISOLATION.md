# S-Pen Phantom RF Stackup, Antenna Keepout & Wacom EMR Isolation Specification

**Document ID:** `docs/RF_AND_EMR_ISOLATION.md`  
**PCB Stackup:** JLCPCB `JLC04081H-7628` (4-Layer, `0.8 mm` nominal, `8.0 x 30.0 mm`)  
**Antenna:** Pulse Electronics `W3008` (`C581402`, `3.2 x 1.6 x 1.1 mm`)  
**Date Anchor:** 2026-12-09  

## 1. 4-Layer `0.8 mm` PCB Stackup (`JLC04081H-7628`)

| Layer | Material / Copper | Thickness (mm) | Dielectric `Er` | Role |
| :--- | :--- | :--- | :--- | :--- |
| Top Solder Mask | LPI Green/Black (`C1=1.2 mil`, `C2=0.6 mil`) | 0.015 - 0.030 | 3.8 | RF & SMT mask |
| **L1 (`F.Cu`)** | 1 oz Copper | 0.0350 | - | All SMT components, 50 Ohm CPWG RF feedline, SPI/I2C/GPIO |
| Prepreg 1 | 7628 (1x ply) | 0.2104 | 4.4 | RF reference dielectric between L1 and L2 |
| **L2 (`In1.Cu`)** | 0.5 oz Copper | 0.0152 | - | Solid unbroken `GND` plane (terminates strictly at `W3008` keepout) |
| Core | FR-4 Core | 0.3000 | 4.6 | Structural core |
| **L3 (`In2.Cu`)** | 0.5 oz Copper | 0.0152 | - | `+1V8`, `VBAT`, and low-speed signal routing |
| Prepreg 2 | 7628 (1x ply) | 0.2104 | 4.4 | Bottom dielectric |
| **L4 (`B.Cu`)** | 1 oz Copper | 0.0350 | - | 4-pad ENIG magnetic pogo dock pads (`Z = 152.0 - 162.5 mm`) & GND pour |
| **Total Stackup** | Nominal `0.80 mm` (`0.8212 mm` sum) | **0.8212** | - | Matches `0.85 mm` PA12 PCB slide rails |

## 2. 50 Ohm Coplanar Waveguide with Ground (CPWG) Geometry

- **Layer Pair:** `F.Cu` signal trace referenced over solid `In1.Cu` `GND` (`h = 0.2104 mm`, `Er = 4.4`) with coplanar `F.Cu` ground pours on both sides.
- **Trace Width (`W`):** `0.31 mm` (verified via 2D Laplace electrostatic solver accounting for LPI solder mask `Er = 3.8` and 70 deg trapezoidal etch).
- **Coplanar Gap (`G`):** `0.20 mm` symmetrical on both sides of the feedline.
- **Ground Stitching Vias:** `0.30 mm` drill / `0.50 mm` pad vias placed along both edges of the CPWG feedline at pitch `<= 1.20 mm` (guided wavelength at 2.45 GHz is `lambda_g = 69.05 mm`, giving `< lambda_g / 57`, well below the `lambda_g / 20` mode-suppression threshold).
- **RF Path:** `U1` (`nRF54L15-QFAA-R`) Pin 31 (`ANT`) -> shunt/series 0402 Pi/T matching footprint -> `AE1` (`Pulse W3008`) Pad 1 (`Feed`).

## 3. `Pulse W3008` (`C581402`) Footprint, Keepout & Matching Network

- **Selected Component:** Pulse `W3008` (`LCSC C581402`, JLCPCB Extended Economic PCBA eligible, `3.2 x 1.6 x 1.1 mm`, ceramic loaded PIFA, `66%` nominal efficiency, `1.1 dBi` peak gain).
- **4-Layer Keepout Zone:** **`4.00 x 4.25 mm`** strictly copper-free, trace-free, via-free, and pour-free on **ALL 4 layers** (`F.Cu`, `In1.Cu`, `In2.Cu`, `B.Cu`) at the rear tail end of the PCB (`Z = 172.0 - 176.25 mm`).
- **3-Pad Footprint Topology:**
  - **Pad 1 (RF Feed):** `0.80 x 0.65 mm`, connected to 50 Ohm CPWG output of Pi/T matching network.
  - **Pad 2 (Shorting GND):** `0.80 x 0.65 mm`, tied directly to `F.Cu` / `In1.Cu` `GND` edge via multiple `0.30 mm` vias.
  - **Pad 3 (Capacitive Load GND):** `0.80 x 1.60 mm`, tied to `GND` per Pulse `W3008` Issue 1946 datasheet.
- **Universal 4-Pad 0402 Pi/T Matching Network:**
  - **Rev A Default Population:** Series element populated with `0 Ohm` 0402 Basic jumper (`C17168`, `0402WGF0000TCE`); shunt pads left DNP (`DNI`) for baseline VNA characterization.
  - **Bench Tuning Passives (0402 High-Q C0G & Wirewound):** `C76900` (`1.5 pF` GJM1555C), `C3885830` (`10 pF` GJM1555C), `C703121` (`2.5 nH` LQW15AN), `C3221977` (`2.4 nH` LQW15AN), `C91240` (`2.2 nH` LQW15AN), `C781678` (`1.0 nH` SDCL1005C), `C370227` (`4.7 nH` SDCL1005C).

## 4. NanoVNA-H4 / LiteVNA-64 In-Housing Tuning Procedure

1. Remove the `0 Ohm` `C17168` series jumper between `U1` Pin 31 and the Pi/T network to isolate the `nRF54L15` radio pin.
2. Solder a `0.047 in` semi-rigid 50 Ohm coax pigtail (fitted with 3x Fair-Rite #43 ferrite choke beads to suppress outer-shield common-mode currents) directly to the matching-network input pad and adjacent `In1.Cu` ground via.
3. Perform SOLT calibration at the SMA reference plane and apply electrical port-extension compensation to the soldered pigtail tip.
4. Assemble the PCB inside the **PA12 tailcap + dome endcap** (`Er ~ 2.9`, `2.8 mm` rear air gap) with the `401015` LiPo, `MLT-5020` buzzer, and N35 magnets installed, and hold the pen in a normal writing grip (hand touches `Z = 35 - 115 mm`, keeping `> 55 mm` clear of the rear antenna).
5. Measure `S11` across `2400 - 2483.5 MHz` (expect ~`40 - 70 MHz` downward shift from PA12 dielectric loading). Plot impedance on the Smith chart and select 0402 Pi/T values to achieve **`S11 <= -10 dB` (`VSWR <= 1.92:1`) across the full `2400 - 2483.5 MHz` BLE band**.

## 5. Wacom EMR (`EJ-PX510`) Interference & Isolation Physics

- **Wacom EMR Operating Frequencies:** `562.50 kHz` (write / hover), `531.25 kHz` (side button depressed), `593.75 kHz` (eraser / alternate mode).
- **Spatial Separation & $1/r^3$ Dipole Isolation:**
  - The `EJ-PX510` ferrite core spans `Z = 4.0 - 19.0 mm` (centroid `Z = 11.5 mm`), and the internal passive LC PCB ends at `Z = 55.0 mm`.
  - The active `spen-phantom` PCB begins at `Z = 146.2 mm` (`r = 134.7 mm` from ferrite centroid; `r = 127.2 mm` from ferrite rear edge).
  - Near-field magnetic dipole coupling decays as $1/r^3$ (`60 dB/decade`): relative to a `5 mm` reference coil distance, axial separation yields **`85.8 dB`** isolation from the ferrite centroid and **`84.3 dB`** from the ferrite rear edge, exceeding the **`> 80 dB`** design floor.
- **Eliminating Switching Regulator Harmonics (`TPS7A0218PDBVR` vs `TPS62840`):**
  - Low-Iq PFM buck converters such as `TPS62840` burst-switch across `500 - 660 kHz` at light loads, radiating magnetic harmonics directly into the `531.25 - 593.75 kHz` Wacom EMR passband and causing cursor jitter or false side-button triggers.
  - Replacing the buck with the **`TPS7A0218PDBVR`** ultra-low-Iq linear LDO (`1.80 V`, `25 nA` $I_q$, zero switching elements) eliminates `500 - 660 kHz` emissions completely.

## 6. Magnetic Pogo Dock Placement & Magnet Saturation Analysis

- **Placement:** `Z = 152.0 - 162.5 mm` on `B.Cu` (`-Y` flat face), maintaining `> 9.5 mm` from the `Pulse W3008` keepout edge (`> 10 mm` from the antenna ceramic body) and `97.0 mm` from the end of the `EJ-PX510` LC tank (`133.0 mm` from the ferrite rear edge).
- **Static Magnetic Field at Ferrite Core:** Two `2.0 x 1.0 mm` N35 neodymium magnets (`B_r ~ 1.2 T`) produce a combined axial field of **`0.51 uT`** at `r = 133 mm` (less than 1% of Earth's ~`50 uT` geomagnetic field), guaranteeing zero permeability shift or saturation of the Wacom EMR MnZn/NiZn ferrite core and zero 2.4 GHz antenna detuning.
