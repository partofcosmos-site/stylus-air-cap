# S-Pen Phantom Mechanical Specification

**Document ID:** `docs/MECHANICAL_SPEC.md`  
**Target Stylus:** Samsung Galaxy Tab S9 FE+ S Pen (`EJ-PX510`)  
**Enclosure Material:** SLS PA12 Nylon (matte natural / dyed, dielectric constant `Er ~ 2.9` at 2.45 GHz)  
**Date Anchor:** 2026-12-09  

## 1. Global Axial Coordinate System (`Z` Axis)

All mechanical, PCB, RF, and Wacom EMR clearances are referenced from the nib tip (`Z = 0.0 mm`) along the pen longitudinal axis toward the rear endcap (`+Z`):

| Axial Station (`Z`, mm) | Feature / Subsystem | Length (mm) | Notes |
| :--- | :--- | :--- | :--- |
| `0.0 - 19.0` | `EJ-PX510` tapered tip & Wacom EMR ferrite core (`4.0 - 19.0 mm`) | 19.0 | Stock pen untouched |
| `19.0 - 55.0` | `EJ-PX510` internal LC tank PCB & side button | 36.0 | Stock pen untouched |
| `121.0 - 145.0` | PA12 slip-on D-flat overlap sleeve (3-finger split-collet) | 24.0 | `0.30 mm` silicone/TPU liner recess |
| `145.0 - 146.0` | Internal structural bulkhead | 1.0 | Isolates stock pen tail from electronics bay |
| `146.0 - 179.0` | Internal electronics bay (`8.30 x 7.80 x 33.0 mm`) | 33.0 | Houses PCB, LiPo, buzzer, button, LED |
| `146.2 - 176.2` | 4-layer PCB (`8.0 x 30.0 x 0.80 mm`, `JLC04081H-7628`) | 30.0 | Retained in `0.85 mm` molded slide rails |
| `152.0 - 162.5` | Flush flat-side 4-pad magnetic pogo dock cutout (`-Y`) | 10.5 | 4x `2.54 mm` pitch pads + 2x `2x1 mm` N35 magnets |
| `172.0 - 176.25` | `Pulse W3008` (`C581402`) 4-layer copper-free keepout | 4.25 | Zero metal, zero PCB rails in this zone |
| `176.2 - 179.0` | Rear antenna air gap behind `Pulse W3008` | 2.8 | Minimizes PA12 dielectric loading |
| `179.0 - 182.4` | Snap-fit PA12 RF-transparent rear dome endcap | 3.4 | `0.85 mm` uniform shell with detent ring |

## 2. Enclosure Cross-Section & Retention Geometry (`cad/spen_phantom_tailcap.scad`)

- **Outer Profile:** `10.0 mm` (X) x `9.5 mm` (Y) rounded stadium with `R = 3.2 mm` corner radii and `0.85 mm` nominal wall thickness.
- **EJ-PX510 D-Flat Sleeve Bore:** Matches the stock pen `8.20 mm` cylindrical OD and `7.70 mm` flat-to-back chord (`-Y` flat side). An added `0.30 mm` radial recess accommodates a thin silicone or TPU friction liner so the sleeve grips securely without scratching the anodized/matte pen barrel.
- **3-Finger Split-Collet:** Three `0.90 mm` wide x `18.0 mm` long axial relief slots at `90 deg`, `210 deg`, and `330 deg` allow compliant snap-on retention across `+/-0.10 mm` print tolerances.
- **PCB Guide Rails:** Dual `0.85 mm` high x `0.55 mm` deep internal ledges hold the `0.80 mm` PCB cleanly along `Z = 146.0 - 171.8 mm` and terminate before the `Pulse W3008` keepout at `Z = 172.0 mm`.

## 3. User Interface & Acoustic Openings

- **Living-Hinge Tactile Button (`+Y` spine, `Z = 156.0 mm`):** `8.0 x 3.0 mm` cantilever pad separated by `0.45 mm` U-slots with an internal thinning pocket reducing the flex root to `0.55 mm`, actuating the `GT-TC024C` side/top tactile switch directly beneath.
- **Acoustic Buzzer Vents (`+Y` spine, `Z = 166.5 mm`):** Three `1.10 mm` diameter circular ports spaced `1.90 mm` center-to-center directly above the `MLT-5020` `4 kHz` piezo aperture (`> 78 dBA` at `10 cm`).
- **RGB Status LED Pinhole (`+Y` spine, `Z = 162.2 mm`):** `1.00 mm` aperture directly above `XL-1615RGBC-RF` (optional clear UV-resin lightpipe drop).
- **Magnetic Pogo Dock Window (`-Y` flat face, `Z = 152.0 - 162.5 mm`):** `4.60 x 10.50 mm` flush cutout exposing the 4 ENIG `B.Cu` landing pads (`VBUS`, `GND`, `SWDIO`, `SWCLK`) and flanking `2.0 x 1.0 mm` N35 magnets.

## 4. Rear Dome Endcap (`cad/spen_phantom_endcap.scad`)

- **RF-Transparent Dome:** `0.85 mm` hollow PA12 stadium dome extending `3.40 mm` behind `Z = 179.0 mm`.
- **Snap-Fit Detent Ring:** `2.10 mm` insertion skirt (`0.12 mm` per-side SLS clearance, 4x `0.70 mm` flex notches) with a `0.30 mm` radial detent bead locking into the tailcap groove at `Z = 177.8 mm`. The plug terminates at `Z = 176.9 mm`, preserving `0.7 mm` axial clearance to the rear edge of the PCB and `2.8 mm` to the exterior rear dome wall.

## 5. Mass & Center-of-Gravity Budget

| Component | Mass (g) | Axial Centroid (`Z`, mm) |
| :--- | :--- | :--- |
| Stock `EJ-PX510` S Pen | 8.70 | 68.0 |
| PA12 Tailcap + Dome Endcap | 2.65 | 153.5 |
| Populated 4-Layer PCB (`8 x 30 mm`) | 1.35 | 161.0 |
| `401015` 40 mAh 1S LiPo Cell | 1.10 | 154.3 |
| `MLT-5020` Buzzer + 2x N35 Magnets | 0.45 | 162.0 |
| **Total Active Module** | **5.55** | **156.1** |
| **Combined S-Pen Phantom** | **14.25** | **102.3** |
