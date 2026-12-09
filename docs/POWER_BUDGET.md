# S-Pen Phantom Power Budget & Runtime Model

**Document ID:** `docs/POWER_BUDGET.md`  
**Battery Cell:** `401015` 1S LiPo (`40.0 mAh` nominal, `3.7 V`, `90%` usable = `36.0 mAh` down to `3.50 V` cutoff)  
**Regulator:** `TPS7A0218PDBVR` (`1.80 V` linear LDO, `I_q = 0.025 uA`)  
**Date Anchor:** 2026-12-09  

## 1. Static & Subsystem Current Floor (`1.80 V` Rail / `VBAT`)

Because `TPS7A0218PDBVR` is a linear LDO, `I_BAT = I_LOAD + I_q`. All currents below are referenced to the `401015` battery terminals:

| Subsystem / State | Active Current | Duty / Notes | Average Contribution (`uA`) |
| :--- | :--- | :--- | :--- |
| `nRF54L15-QFAA-R` System ON Idle (GRTC + RAM retention) | `1.80 uA` | Reconciled NCS v3.3 System ON sleep floor | `1.80` |
| `TPS7A0218PDBVR` LDO Quiescent (`I_q`) | `0.025 uA` | Continuous | `0.03` |
| `XB5353A` Battery Protection IC | `2.50 uA` | Continuous | `2.50` |
| `SiP32431` Gated VBAT Switch (OFF leakage) | `0.01 uA` | Pulsed ON `1 ms` every `60 s` (`< 0.01 uA` avg) | `0.01` |
| `LSM6DSV16XTR` Low-Power Wake-on-Motion (ASC Idle) | `9.00 uA` | `1.875 Hz` ultra-low-power accel wake | `9.00` |
| `LSM6DSV16XTR` Active 6-Axis Air Actions (`120 Hz`) | `650.0 uA` | Active only during writing / gesture sessions | See Profile 2 |
| BLE Ext Adv Set 1 (Apple Find My `0x004C`, `2000 ms`) | `8.20 uA` | `0 dBm` TX, 3 channels, 37-byte PDU | `8.20` (Lost Mode) |
| BLE Ext Adv Set 2 (Google FMDN `0xFEAA`, `2000 ms`) | `8.62 uA` | `0 dBm` TX, 3 channels, 37-byte PDU | `8.62` (Lost Mode) |
| BLE HOGP + Vendor GATT Connected (`15 ms` CI) | `380.0 uA` | Active tablet session | See Profile 2 |
| `MLT-5020` 4 kHz Buzzer (Differential Drive) | `18.0 mA` | On-demand Find-Me chirp (`5 s` = `0.025 mAh`) | Negligible avg |

## 2. Profile 1: Lost Mode (Continuous Dual-Network Beaconing)

When separated from the Galaxy Tab S9 FE+, `LSM6DSV16XTR` powers down after 30 min stationary while `nRF54L15` remains at its reconciled `1.80 uA` System ON idle floor and Extended Advertising Set 1 (Apple Find My) and Set 2 (Google Find Hub / FMDN) beacon every `2000 ms`:

| Component | Average Current (`uA`) | Share |
| :--- | :--- | :--- |
| `nRF54L15` System ON Idle (GRTC + RAM) | `1.80` | 8.5% |
| `TPS7A0218PDBVR` + `XB5353A` + `SiP32431` | `2.54` | 12.0% |
| Set 1 Apple Find My (`2000 ms`, `0 dBm`) | `8.20` | 38.8% |
| Set 2 Google Find Hub FMDN (`2000 ms`, `0 dBm`) | `8.62` | 40.7% |
| **Total Lost Mode Average Current** | **`21.16 uA`** | **100.0%** |

- **Usable Battery Capacity:** `36.0 mAh = 36,000 uAh` (`90%` of `40.0 mAh` `401015` cell).
- **Calculated Lost Mode Runtime:**
  $$\text{Runtime}_{\text{Lost}} = \frac{36{,}000\ \mu\text{Ah}}{21.16\ \mu\text{A} \times 24\ \text{h/day}} = \mathbf{70.9\ \text{days}}$$

## 3. Profile 2: Daily Student Use (Active Notes + Air Actions + Overnight Standby)

Models a full `24.0 h` study cycle combining active Samsung Notes / Slides Air Actions sessions with desk and backpack standby:

| Daily Activity Block | Duration (`h/day`) | Block Current (`uA`) | Daily Charge (`mAh/day`) |
| :--- | :--- | :--- | :--- |
| Active Air Actions & HOGP Session (`120 Hz` IMU + BLE + MCU) | `2.25` | `1,092.5` | `2.458` |
| Desk / Backpack Standby (`1.80 uA` MCU + `9.0 uA` ASC + `2.54 uA` PMIC + `6.5 uA` Adv) | `21.75` | `19.84` | `0.432` |
| Daily Find-Me Buzzer (`1.5 s/day` avg) + RGB Status Cues | `< 0.01` | `18,000` peak | `0.013` |
| **24-Hour Total / Average** | **`24.00`** | **`121.0 uA` avg** | **`2.903 mAh/day`** |

- **Calculated Daily Student Use Runtime:**
  $$\text{Runtime}_{\text{Daily}} = \frac{36.0\ \text{mAh}}{2.903\ \text{mAh/day}} = \mathbf{12.4\ \text{days}}$$

## 4. Charging Time & Low-Battery Protection

- **Charge Rate (`MCP73831`, `R_PROG = 20 kOhm`):** `50 mA` CC phase (`0 - 80%` in ~`38 min`), CV taper to `4.20 V` (`0 - 100%` in ~`65 min`).
- **Low-Battery Inhibit (`< 3.50 V`):** Firmware sets `buzzerInhibited = 1` in `STATUS` (`50480004`), disables `120 Hz` IMU streaming, and reserves remaining energy for `2000 ms` Find My / FMDN recovery beaconing.
