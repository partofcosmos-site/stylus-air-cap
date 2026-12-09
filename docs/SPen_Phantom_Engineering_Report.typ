#set page(paper: "a4", margin: (x: 18mm, y: 18mm), numbering: "1 / 1")
#set text(font: "Segoe UI", size: 9.5pt, fill: rgb("#141413"))
#set heading(numbering: "1.1")
#show heading.where(level: 1): it => {
  v(10pt)
  block(stroke: (bottom: 1.2pt + rgb("#ea580c")), inset: (bottom: 4pt), width: 100%)[
    #text(size: 13pt, weight: "bold", fill: rgb("#141413"), it)
  ]
  v(4pt)
}
#show heading.where(level: 2): it => {
  v(6pt)
  text(size: 10.5pt, weight: "bold", fill: rgb("#141413"), it)
  v(2pt)
}

#rect(fill: rgb("#f4f3ef"), stroke: 0.75pt + rgb("#c9c6bc"), width: 100%, inset: 14pt)[
  #text(size: 8.5pt, weight: "bold", fill: rgb("#ea580c"))[HACK CLUB PHANTOM · OPEN-SOURCE HARDWARE SPECIFICATION]
  #v(3pt)
  #text(size: 20pt, weight: "bold")[S-Pen Phantom (`spen-phantom`)]
  #v(2pt)
  #text(size: 10.5pt, fill: rgb("#444340"))[Ultra-Compact Dual-Network BLE Tracker & 6-Axis Air Actions Tailcap for Samsung Galaxy Tab S9 FE+ S Pen (`EJ-PX510`)]
  #v(6pt)
  #text(size: 8.5pt, fill: rgb("#5a5955"))[Rev 1.0 · Target MCU: Nordic nRF54L15-QFAA-R · 4-Layer 0.8 mm JLC04081H-7628 · MIT License]
]

= Executive Overview

The passive Samsung Galaxy Tab S9 FE+ S Pen (`EJ-PX510`, 145.04 mm length, 8.20 mm OD, 7.70 mm flat-to-back, 8.7 g) relies on batteryless Wacom EMR induction (`531.25-593.75 kHz`) and therefore lacks Bluetooth, Air Actions, and Find My tracking. `spen-phantom` is a 3.76 g slip-on PA12 MJF rear tailcap that adds Apple Find My / OpenHaystack, Google Find Hub (FMDN), 6-axis Air Actions, and a 75 dB acoustic Find-Me buzzer without opening or modifying the stylus.

#table(
  columns: (1.5fr, 1fr, 1.8fr),
  stroke: 0.5pt + rgb("#c9c6bc"),
  fill: (_, y) => if y == 0 { rgb("#e6e4dd") } else { white },
  inset: 6pt,
  [*Subsystem*], [*Stock EJ-PX510*], [*With `spen-phantom`*],
  [Wacom EMR Writing], [Native passive], [Unchanged (>80 dB isolation, zero switching EMI)],
  [Crowd-Sourced Tracking], [None], [Apple Find My (`0x004C`) + Google FHN (`0xFEAA`)],
  [6-Axis Air Actions], [None], [6 gestures + 3 button presses via BLE HOGP & GATT],
  [Acoustic Find-Me], [None], [4 kHz `MLT-5020` (75 dB) + Kalman RSSI radar],
  [Mass & Runtime], [8.7 g / passive], [12.46 g total · 70.9 days Lost Mode / 12.4 days daily],
)

= Mechanical Enclosure & Wacom EMR Isolation

The tailcap uses a `10.0 x 9.5 mm` rounded-stadium outer profile (`R = 3.2 mm`, `0.85 mm` wall). A 24.0 mm 3-finger PA12 compliant split-collet (`z = 121.0-145.0 mm`) with a `0.30 mm` Shore 70A flat liner grips the pen barrel reversibly. All active electronics sit behind a `1.0 mm` bulkhead at `z >= 146.0 mm`, over 91 mm behind the EMR LC PCB (`z <= 55 mm`). Because magnetic dipole coupling decays as $1/r^3$, isolation exceeds 80 dB across the `531.25 / 562.50 / 593.75 kHz` EMR band.

#grid(
  columns: (1fr, 1fr),
  gutter: 10pt,
  figure(image("../cad/renders/assembly_cutaway.png", width: 100%), caption: [Cutaway assembly showing collet, 8x30 mm PCB, LiPo, and 2.8 mm RF air gap.]),
  figure(image("../cad/renders/tailcap_iso.png", width: 100%), caption: [Parametric PA12 tailcap with living-hinge button, acoustic vents, and pogo slot.]),
)

= Electrical Architecture & 4-Layer RF PCB

To prevent PFM switching harmonics from coupling into the 562.5 kHz Wacom digitizer, the design rejects switching buck converters (`TPS62840`) in favor of a 25 nA quiescent-current linear LDO (`TPS7A0218PDBVR`, `C3748843`). Every active logic net runs at 1.8 V, using dual low-threshold N-MOSFETs (`2x SI3134KDWA-TP`, `C3290118`, guaranteed `700 mOhm @ 1.8 V`) to drive the `MLT-5020` buzzer and `XL-1615RGBC-RF` RGB LED directly from `VBAT`.

- *MCU:* Nordic `nRF54L15-QFAA-R` (`C42458750`) with `32.000 MHz` `TZ2002B` (`C596605`) and internal 32 kHz LFRC. System-OFF wake is strictly routed to Port 0 (`P0.02` IMU INT1, `P0.03` Air Button) per nRF54L15 hardware rules; Errata [100] (`P1.04-P1.07`) is mitigated via high-Z `SiP32431` gating on `P1.04` and open-drain `MCP73832` (`C38066`) / clamped `STAT` on `P1.05`.
- *IMU:* ST `LSM6DSV16XTR` (`C5267406`, Mode 1 I2C `0x6A`, `WHO_AM_I = 0x70`, 10.5 uA ASC wake-on-motion, SFLP Game Rotation Vector), kept `DNP` on the JLCPCB Economic PCBA BOM for clean hand-reflow.
- *RF Stackup:* 4-layer 0.8 mm `JLC04081H-7628` (`8.0 x 30.0 mm`), `0.31 mm` 50 Ohm CPWG feedline (`0.20 mm` gap) over solid `In1.Cu` GND plane feeding a `Pulse W3008` (`C581402`) chip antenna inside a `4.00 x 4.25 mm` 4-layer copper keepout.

#figure(image("pcb_top.svg", width: 88%), caption: [KiCad 10 exported top copper & silkscreen preview of the 8.0 x 30.0 mm 4-layer PCB.])

= Firmware, Multi-Set BLE & Power Budget

The Zephyr RTOS (NCS v3.3+) firmware multiplexes three concurrent BLE Extended Advertising sets: Set 0 (connectable 3-report composite BLE HOGP + Vendor GATT `50480001..0006`), Set 1 (Apple Find My 28-byte P-224 key on `0x004C`), and Set 2 (Google Find Hub 20-byte EID on `0xFEAA`). The pure-C11 Air Actions engine passes 24/24 host unit tests (`clang -std=c11 -Wall -Wextra -Werror`) covering all 6 Air Actions, handwriting tremor rejection, NaN/zero-dt hardening, and rollover-safe refractory timers.

#table(
  columns: (2fr, 1fr, 1fr, 1fr),
  stroke: 0.5pt + rgb("#c9c6bc"),
  fill: (_, y) => if y == 0 { rgb("#e6e4dd") } else { white },
  inset: 6pt,
  [*Operating Profile (`401015` 40 mAh, 85% usable)*], [*Avg Current*], [*401015 Runtime*], [*LP400718 (35 mAh)*],
  [1. Pure Lost-Mode Tracker (Find My + FHN + HOGP)], [19.99 uA], [*70.9 days*], [62.6 days],
  [2. Standby w/ Wake-on-Motion (10.5 uA ASC)], [35.74 uA], [*39.6 days*], [34.9 days],
  [3. Daily Student Use (2 h active + 22 h standby)], [114.20 uA], [*12.4 days*], [10.9 days],
  [4. Continuous Find-Me Buzzer (4 kHz, 25% duty)], [26.01 mA], [*70.6 min*], [61.8 min],
)

Buzzer droop simulation at `VBAT = 3.50 V` (`R_tot = 704 mOhm`, `2x 47 uF` reservoir caps, 60% X5R DC-bias derated) yields `V_min = 3.443 V`, preserving `+1.193 V` headroom above the `TPS7A0218` 2.25 V dropout ceiling.

= Zero-Root Companion App, Web-BLE & India-Safe BOM

- *Android Companion (`android-companion/`):* Zero-root Kotlin + Jetpack Compose app for Galaxy Tab S9 FE+ (`SM-X610`, One UI 9) using `connectedDevice` Foreground Service + `CompanionDeviceService` + `AirActionsAccessibilityService` + 1D Kalman RSSI proximity radar.
- *Web-BLE Verifier (`tools/spen_phantom_verify.html`):* Offline Chrome Web-BLE bring-up console with live 6-axis IMU plotting, buzzer/LED tests, beacon key provisioning, and Simulated Demo Mode.
- *India-Safe Hack Club PHANTOM BOM (`bom.csv`):* Total prototype cost is approximately USD 55 (JLCPCB Economic PCBA + Global Standard Direct Line to India, LCSC `LSM6DSV16XTR`, Sharvi 401015 LiPo, Probots 4P magnetic pogo, Patel Magnets N35, and Print Legion / 3Ding India PA12 enclosure).
