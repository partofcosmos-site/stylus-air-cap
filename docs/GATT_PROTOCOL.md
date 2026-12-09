# S-Pen Phantom BLE GATT Protocol Specification

**Document ID:** `docs/GATT_PROTOCOL.md`  
**Canonical Implementation:** `android-companion/app/src/main/java/com/spenphantom/app/SPenPhantomGatt.kt`  
**Transport:** BLE 5.4 (LESC Bonded, `MTU = 247`, Little-Endian Wire Format)  
**Date Anchor:** 2026-12-09  

## 1. Service & Characteristic UUID Map

Base 128-bit UUID: `5048xxxx-5350-454E-5048-414E544F4D00` (`"PH..-SP-EN-PH-ANTOM\0"`).  
Standard SIG services running alongside the vendor service: Battery Service (`0x180F` / `0x2A19`) and HID over GATT (`0x1812`).

| Characteristic | UUID | Properties | Size | Direction |
| :--- | :--- | :--- | :--- | :--- |
| **Vendor Primary Service** | `50480001-5350-454E-5048-414E544F4D00` | Primary Service | - | - |
| **`EVENT_TX`** | `50480002-5350-454E-5048-414E544F4D00` | Notify | 8 B | Pen -> Host |
| **`IMU_STREAM`** | `50480003-5350-454E-5048-414E544F4D00` | Notify | 20 B | Pen -> Host |
| **`STATUS`** | `50480004-5350-454E-5048-414E544F4D00` | Read, Notify | 16 B | Pen -> Host |
| **`CONTROL_RX`** | `50480005-5350-454E-5048-414E544F4D00` | Write (LESC Enc) | 1 - 29 B | Host -> Pen |
| **`CONTROL_ACK`** | `50480006-5350-454E-5048-414E544F4D00` | Notify | 6 B | Pen -> Host |

## 2. Binary Packet Layouts (Strict Little-Endian)

### 2.1 `EVENT_TX` (`50480002`, 8 bytes)
| Offset | Type | Field | Description |
| :--- | :--- | :--- | :--- |
| `0` | `uint8` | `opcode` | `GestureOpcode` (`0x10..0x31`) |
| `1` | `uint8` | `confidence` | Classifier confidence (`0..100%`) |
| `2` | `uint8` | `profileId` | Active `AirActionsProfile` (`0..3`) |
| `3` | `uint8` | `flags` | Bitfield (button state / source flags) |
| `4..7` | `uint32` | `timestampMs` | Monotonic Zephyr uptime in milliseconds |

### 2.2 `IMU_STREAM` (`50480003`, 20 bytes)
| Offset | Type | Field |
| :--- | :--- | :--- |
| `0..3` | `uint32` | `timestampMs` |
| `4..9` | `int16[3]` | `axRaw`, `ayRaw`, `azRaw` |
| `10..15` | `int16[3]` | `gxRaw`, `gyRaw`, `gzRaw` |
| `16..17` | `int16` | `tempRaw` |
| `18` | `uint8` | `seq` |
| `19` | `uint8` | `flags` |

### 2.3 `STATUS` (`50480004`, 16 bytes)
| Offset | Type | Field | Description |
| :--- | :--- | :--- | :--- |
| `0..1` | `uint16` | `batteryMv` | Gated SAADC `VBAT` in millivolts |
| `2` | `uint8` | `batteryPct` | State of charge (`0..100`) |
| `3` | `uint8` | `chargingState` | `0` = discharging, `1` = charging, `2` = full |
| `4` | `uint8` | `activeProfileId` | `0..3` (`AirActionsProfile`) |
| `5` | `uint8` | `beaconMask` | Bit 0: HID, Bit 1: Find My (`0x004C`), Bit 2: FHN (`0xFEAA`) |
| `6` | `uint8` | `imuState` | `0` = ASC idle, `1` = 120 Hz active, `2` = streaming |
| `7` | `uint8` | `buzzerInhibited` | `0` = ready, `1` = inhibited (`VBAT < 3.50 V`) |
| `8..11` | `uint32` | `uptimeSec` | Uptime in seconds |
| `12..14` | `uint8[3]` | `fwMajor`, `fwMinor`, `fwPatch` | Semantic firmware version |
| `15` | `uint8` | `errorFlags` | Subsystem fault bitmask |

### 2.4 `CONTROL_ACK` (`50480006`, 6 bytes)
- `[0] uint8 cmdOpcode`, `[1] uint8 status` (`0x00` OK, `0x01` invalid len, `0x02` unknown cmd, `0x03` invalid param, `0x04` low battery, `0xFF` internal error), `[2..5] uint32 detail`.

## 3. `CONTROL_RX` (`50480005`) Commands (`0x01..0x08`)

| Opcode | Name | Payload Format | Function |
| :--- | :--- | :--- | :--- |
| `0x01` | `CMD_BUZZER_RING` | `[0x01, pattern(u8), durationMs(u16 LE)]` | `pattern`: `0`=stop, `1`=chirp, `2`=find-me siren |
| `0x02` | `CMD_LED_SET` | `[0x02, r, g, b, mode]` | `mode`: `0`=solid, `1`=blink, `2`=breathe |
| `0x03` | `CMD_SET_PROFILE` | `[0x03, profileId(u8)]` | `0`=Universal Media, `1`=Samsung Notes, `2`=Camera, `3`=Presentation |
| `0x04` | `CMD_IMU_STREAM` | `[0x04, enable(0/1), rateHz(u8)]` | Start/stop 20-byte raw IMU stream |
| `0x05` | `CMD_SET_FINDMY_KEY` | `[0x05, key28[28]]` | Provision 28-byte P-224 key (28 zeros disables Set 1) |
| `0x06` | `CMD_SET_FHN_EID` | `[0x06, eid20[20], hashedFlags(u8)]` | Provision 20-byte FMDN EID (20 zeros disables Set 2) |
| `0x07` | `CMD_REQUEST_STATUS` | `[0x07]` | Trigger immediate 16-byte `STATUS` notification |
| `0x08` | `CMD_SYSTEM_CTRL` | `[0x08, action(u8)]` | `0x01`=System OFF, `0x02`=Soft Reset, `0x03`=Clear Beacons |

## 4. Gesture Opcodes (`0x10..0x31`) & Profiles

- **Air Actions (`0x10..0x15`):** `0x10` `SWIPE_UP`, `0x11` `SWIPE_DOWN`, `0x12` `SWIPE_LEFT`, `0x13` `SWIPE_RIGHT`, `0x14` `CIRCLE_CW`, `0x15` `CIRCLE_CCW`.
- **Button Actions (`0x20..0x22`):** `0x20` `BTN_SINGLE_CLICK`, `0x21` `BTN_DOUBLE_CLICK`, `0x22` `BTN_LONG_PRESS`.
- **Reverse Find-Tablet (`0x30..0x31`):** `0x30` `FIND_TABLET_RING`, `0x31` `FIND_TABLET_STOP`.
