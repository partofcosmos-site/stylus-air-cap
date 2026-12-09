package com.spenphantom.app

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.UUID

/**
 * Canonical BLE GATT protocol layer for S-Pen Phantom (nRF54L15 / Zephyr NCS v3.3+).
 *
 * Defines 128-bit Vendor Service & Characteristic UUIDs, Air Actions gesture opcodes,
 * profile IDs, strict little-endian packet parsers, and CONTROL_RX command builders.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
object SPenPhantomGatt {

    // -------------------------------------------------------------------------
    // 128-bit Vendor GATT Service & Characteristic UUIDs
    // Base: 5048xxxx-5350-454E-5048-414E544F4D00 ("PH..-SP-EN-PH-ANTOM\0")
    // -------------------------------------------------------------------------
    val SERVICE_UUID: UUID = UUID.fromString("50480001-5350-454E-5048-414E544F4D00")
    val EVENT_TX_UUID: UUID = UUID.fromString("50480002-5350-454E-5048-414E544F4D00")
    val IMU_STREAM_UUID: UUID = UUID.fromString("50480003-5350-454E-5048-414E544F4D00")
    val STATUS_UUID: UUID = UUID.fromString("50480004-5350-454E-5048-414E544F4D00")
    val CONTROL_RX_UUID: UUID = UUID.fromString("50480005-5350-454E-5048-414E544F4D00")
    val CONTROL_ACK_UUID: UUID = UUID.fromString("50480006-5350-454E-5048-414E544F4D00")

    /** Standard Bluetooth SIG Client Characteristic Configuration Descriptor (0x2902). */
    val CCCD_UUID: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")

    /** Standard Bluetooth SIG Battery Service (0x180F) & Level (0x2A19) + HID (0x1812). */
    val BAS_SERVICE_UUID: UUID = UUID.fromString("0000180f-0000-1000-8000-00805f9b34fb")
    val BATTERY_LEVEL_UUID: UUID = UUID.fromString("00002a19-0000-1000-8000-00805f9b34fb")
    val HIDS_SERVICE_UUID: UUID = UUID.fromString("00001812-0000-1000-8000-00805f9b34fb")

    // -------------------------------------------------------------------------
    // Fixed Wire Sizes & Protocol Constants
    // -------------------------------------------------------------------------
    const val EVENT_PACKET_SIZE = 8
    const val IMU_PACKET_SIZE = 20
    const val STATUS_PACKET_SIZE = 16
    const val CONTROL_ACK_PACKET_SIZE = 6

    const val FINDMY_KEY_LEN = 28
    const val FHN_EID_LEN = 20

    // Beacon bitmask bits (matches ble_multi_adv_get_beacon_mask())
    const val BEACON_MASK_HID = 1 shl 0
    const val BEACON_MASK_FINDMY = 1 shl 1
    const val BEACON_MASK_FHN = 1 shl 2

    // CONTROL_RX command opcodes (0x01..0x08)
    const val CMD_BUZZER_RING = 0x01
    const val CMD_LED_SET = 0x02
    const val CMD_SET_PROFILE = 0x03
    const val CMD_IMU_STREAM = 0x04
    const val CMD_SET_FINDMY_KEY = 0x05
    const val CMD_SET_FHN_EID = 0x06
    const val CMD_REQUEST_STATUS = 0x07
    const val CMD_SYSTEM_CTRL = 0x08

    // CONTROL_ACK status codes
    const val ACK_OK = 0x00
    const val ACK_ERR_INVALID_LEN = 0x01
    const val ACK_ERR_UNKNOWN_CMD = 0x02
    const val ACK_ERR_INVALID_PARAM = 0x03
    const val ACK_ERR_LOW_BATTERY = 0x04
    const val ACK_ERR_INTERNAL = 0xFF

    // CMD_SYSTEM_CTRL sub-actions
    const val SYS_ACTION_SYSTEM_OFF = 0x01
    const val SYS_ACTION_SOFT_RESET = 0x02
    const val SYS_ACTION_CLEAR_BEACONS = 0x03

    // -------------------------------------------------------------------------
    // Gesture Opcodes & Air Actions Profiles
    // -------------------------------------------------------------------------
    enum class GestureOpcode(val code: Int, val label: String) {
        // 6 Air Actions (0x10..0x15)
        SWIPE_UP(0x10, "Swipe Up"),
        SWIPE_DOWN(0x11, "Swipe Down"),
        SWIPE_LEFT(0x12, "Swipe Left"),
        SWIPE_RIGHT(0x13, "Swipe Right"),
        CIRCLE_CW(0x14, "Circle Clockwise"),
        CIRCLE_CCW(0x15, "Circle Counter-Clockwise"),

        // Button Actions (0x20..0x22)
        BTN_SINGLE_CLICK(0x20, "Single Click"),
        BTN_DOUBLE_CLICK(0x21, "Double Click"),
        BTN_LONG_PRESS(0x22, "Long Press"),

        // Reverse Find-Tablet Actions (0x30..0x31)
        FIND_TABLET_RING(0x30, "Find Tablet Ring"),
        FIND_TABLET_STOP(0x31, "Find Tablet Stop");

        companion object {
            private val byCode = entries.associateBy { it.code }
            fun fromCode(code: Int): GestureOpcode? = byCode[code and 0xFF]
        }
    }

    enum class AirActionsProfile(val id: Int, val displayName: String) {
        UNIVERSAL_MEDIA(0, "Universal Media"),
        SAMSUNG_NOTES(1, "Samsung Notes"),
        CAMERA(2, "Camera"),
        PRESENTATION(3, "Presentation");

        companion object {
            private val byId = entries.associateBy { it.id }
            fun fromId(id: Int): AirActionsProfile? = byId[id and 0xFF]
        }
    }

    // -------------------------------------------------------------------------
    // Parsed Packet Data Classes & Strict Little-Endian ByteBuffer Parsers
    // -------------------------------------------------------------------------

    /**
     * EVENT_TX notification payload (8 bytes, little-endian):
     *   [0]    uint8  opcode
     *   [1]    uint8  confidence (0..100)
     *   [2]    uint8  profileId
     *   [3]    uint8  flags
     *   [4..7] uint32 timestampMs
     */
    data class EventPacket(
        val opcode: Int,
        val confidence: Int,
        val profileId: Int,
        val flags: Int,
        val timestampMs: Long
    ) {
        val gesture: GestureOpcode? get() = GestureOpcode.fromCode(opcode)
        val profile: AirActionsProfile? get() = AirActionsProfile.fromId(profileId)

        companion object {
            fun parse(bytes: ByteArray): EventPacket {
                require(bytes.size == EVENT_PACKET_SIZE) {
                    "EventPacket must be $EVENT_PACKET_SIZE bytes, got ${bytes.size}"
                }
                val buf = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
                val opcode = buf.get().toInt() and 0xFF
                val confidence = buf.get().toInt() and 0xFF
                val profileId = buf.get().toInt() and 0xFF
                val flags = buf.get().toInt() and 0xFF
                val timestampMs = buf.int.toLong() and 0xFFFFFFFFL
                return EventPacket(opcode, confidence, profileId, flags, timestampMs)
            }
        }
    }

    /**
     * IMU_STREAM notification payload (20 bytes, little-endian):
     *   [0..3]   uint32 timestampMs
     *   [4..5]   int16  axRaw
     *   [6..7]   int16  ayRaw
     *   [8..9]   int16  azRaw
     *   [10..11] int16  gxRaw
     *   [12..13] int16  gyRaw
     *   [14..15] int16  gzRaw
     *   [16..17] int16  tempRaw
     *   [18]     uint8  seq
     *   [19]     uint8  flags
     */
    data class ImuPacket(
        val timestampMs: Long,
        val axRaw: Short,
        val ayRaw: Short,
        val azRaw: Short,
        val gxRaw: Short,
        val gyRaw: Short,
        val gzRaw: Short,
        val tempRaw: Short,
        val seq: Int,
        val flags: Int
    ) {
        companion object {
            fun parse(bytes: ByteArray): ImuPacket {
                require(bytes.size == IMU_PACKET_SIZE) {
                    "ImuPacket must be $IMU_PACKET_SIZE bytes, got ${bytes.size}"
                }
                val buf = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
                val timestampMs = buf.int.toLong() and 0xFFFFFFFFL
                val ax = buf.short
                val ay = buf.short
                val az = buf.short
                val gx = buf.short
                val gy = buf.short
                val gz = buf.short
                val temp = buf.short
                val seq = buf.get().toInt() and 0xFF
                val flags = buf.get().toInt() and 0xFF
                return ImuPacket(timestampMs, ax, ay, az, gx, gy, gz, temp, seq, flags)
            }
        }
    }

    /**
     * STATUS characteristic read/notify payload (16 bytes, little-endian):
     *   [0..1]  uint16 batteryMv
     *   [2]     uint8  batteryPct (0..100)
     *   [3]     uint8  chargingState (0=discharging, 1=charging, 2=full)
     *   [4]     uint8  activeProfileId
     *   [5]     uint8  beaconMask (bit0=HID, bit1=FindMy, bit2=FHN)
     *   [6]     uint8  imuState (0=ASC idle, 1=120Hz active, 2=streaming)
     *   [7]     uint8  buzzerInhibited (0=ready, 1=low-batt inhibit <3.50V)
     *   [8..11] uint32 uptimeSec
     *   [12]    uint8  fwMajor
     *   [13]    uint8  fwMinor
     *   [14]    uint8  fwPatch
     *   [15]    uint8  errorFlags
     */
    data class StatusPacket(
        val batteryMv: Int,
        val batteryPct: Int,
        val chargingState: Int,
        val activeProfileId: Int,
        val beaconMask: Int,
        val imuState: Int,
        val buzzerInhibited: Boolean,
        val uptimeSec: Long,
        val fwMajor: Int,
        val fwMinor: Int,
        val fwPatch: Int,
        val errorFlags: Int
    ) {
        val activeProfile: AirActionsProfile? get() = AirActionsProfile.fromId(activeProfileId)
        val isHidActive: Boolean get() = (beaconMask and BEACON_MASK_HID) != 0
        val isFindMyActive: Boolean get() = (beaconMask and BEACON_MASK_FINDMY) != 0
        val isFhnActive: Boolean get() = (beaconMask and BEACON_MASK_FHN) != 0
        val firmwareVersion: String get() = "$fwMajor.$fwMinor.$fwPatch"

        companion object {
            fun parse(bytes: ByteArray): StatusPacket {
                require(bytes.size == STATUS_PACKET_SIZE) {
                    "StatusPacket must be $STATUS_PACKET_SIZE bytes, got ${bytes.size}"
                }
                val buf = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
                val batteryMv = buf.short.toInt() and 0xFFFF
                val batteryPct = buf.get().toInt() and 0xFF
                val chargingState = buf.get().toInt() and 0xFF
                val activeProfileId = buf.get().toInt() and 0xFF
                val beaconMask = buf.get().toInt() and 0xFF
                val imuState = buf.get().toInt() and 0xFF
                val buzzerInhibited = (buf.get().toInt() and 0xFF) != 0
                val uptimeSec = buf.int.toLong() and 0xFFFFFFFFL
                val fwMajor = buf.get().toInt() and 0xFF
                val fwMinor = buf.get().toInt() and 0xFF
                val fwPatch = buf.get().toInt() and 0xFF
                val errorFlags = buf.get().toInt() and 0xFF
                return StatusPacket(
                    batteryMv, batteryPct, chargingState, activeProfileId,
                    beaconMask, imuState, buzzerInhibited, uptimeSec,
                    fwMajor, fwMinor, fwPatch, errorFlags
                )
            }
        }
    }

    /**
     * CONTROL_ACK notification payload (6 bytes, little-endian):
     *   [0]    uint8  cmdOpcode
     *   [1]    uint8  status (0x00 = OK)
     *   [2..5] uint32 detail
     */
    data class ControlAckPacket(
        val cmdOpcode: Int,
        val status: Int,
        val detail: Long
    ) {
        val isOk: Boolean get() = status == ACK_OK

        companion object {
            fun parse(bytes: ByteArray): ControlAckPacket {
                require(bytes.size == CONTROL_ACK_PACKET_SIZE) {
                    "ControlAckPacket must be $CONTROL_ACK_PACKET_SIZE bytes, got ${bytes.size}"
                }
                val buf = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
                val cmdOpcode = buf.get().toInt() and 0xFF
                val status = buf.get().toInt() and 0xFF
                val detail = buf.int.toLong() and 0xFFFFFFFFL
                return ControlAckPacket(cmdOpcode, status, detail)
            }
        }
    }

    // -------------------------------------------------------------------------
    // CONTROL_RX Command Packet Builders (0x01..0x08)
    // -------------------------------------------------------------------------

    /** 0x01: Ring piezo buzzer (pattern 0=stop, 1=chirp, 2=find-me siren; durationMs 0..60000). */
    fun buildBuzzerRingCmd(pattern: Int, durationMs: Int): ByteArray {
        require(pattern in 0..0xFF) { "pattern out of uint8 range: $pattern" }
        require(durationMs in 0..0xFFFF) { "durationMs out of uint16 range: $durationMs" }
        return ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN)
            .put(CMD_BUZZER_RING.toByte())
            .put(pattern.toByte())
            .putShort(durationMs.toShort())
            .array()
    }

    /** 0x02: Set RGB PWM LED color and animation mode (0=solid, 1=blink, 2=breathe). */
    fun buildLedSetCmd(r: Int, g: Int, b: Int, mode: Int = 0): ByteArray {
        require(r in 0..0xFF && g in 0..0xFF && b in 0..0xFF && mode in 0..0xFF) {
            "LED parameters must be 0..255"
        }
        return byteArrayOf(
            CMD_LED_SET.toByte(),
            r.toByte(),
            g.toByte(),
            b.toByte(),
            mode.toByte()
        )
    }

    /** 0x03: Select active HOGP Air Actions profile (0..3). */
    fun buildSetProfileCmd(profile: AirActionsProfile): ByteArray =
        byteArrayOf(CMD_SET_PROFILE.toByte(), profile.id.toByte())

    /** 0x04: Enable or disable raw 20-byte IMU streaming over IMU_STREAM_UUID. */
    fun buildImuStreamCmd(enable: Boolean, rateHz: Int = 120): ByteArray {
        require(rateHz in 0..0xFF) { "rateHz out of uint8 range: $rateHz" }
        return byteArrayOf(
            CMD_IMU_STREAM.toByte(),
            if (enable) 0x01 else 0x00,
            rateHz.toByte()
        )
    }

    /**
     * 0x05: Provision or rotate 28-byte Apple Find My (P-224) public key.
     * Pass 28 zero bytes to disable Set 1.
     */
    fun buildSetFindMyKeyCmd(key28: ByteArray): ByteArray {
        require(key28.size == FINDMY_KEY_LEN) {
            "Apple Find My key must be exactly $FINDMY_KEY_LEN bytes, got ${key28.size}"
        }
        return ByteArray(1 + FINDMY_KEY_LEN).also { out ->
            out[0] = CMD_SET_FINDMY_KEY.toByte()
            System.arraycopy(key28, 0, out, 1, FINDMY_KEY_LEN)
        }
    }

    /**
     * 0x06: Provision or rotate 20-byte Google Find Hub (SECP160R1) EID + 1-byte hashed flags.
     * Pass 20 zero bytes to disable Set 2.
     */
    fun buildSetFhnEidCmd(eid20: ByteArray, hashedFlags: Int = 0x00): ByteArray {
        require(eid20.size == FHN_EID_LEN) {
            "Google FHN EID must be exactly $FHN_EID_LEN bytes, got ${eid20.size}"
        }
        require(hashedFlags in 0..0xFF) { "hashedFlags out of uint8 range: $hashedFlags" }
        return ByteArray(1 + FHN_EID_LEN + 1).also { out ->
            out[0] = CMD_SET_FHN_EID.toByte()
            System.arraycopy(eid20, 0, out, 1, FHN_EID_LEN)
            out[1 + FHN_EID_LEN] = hashedFlags.toByte()
        }
    }

    /** 0x07: Trigger an immediate STATUS characteristic notification. */
    fun buildRequestStatusCmd(): ByteArray = byteArrayOf(CMD_REQUEST_STATUS.toByte())

    /** 0x08: System control (SYS_ACTION_SYSTEM_OFF, SOFT_RESET, or CLEAR_BEACONS). */
    fun buildSystemCtrlCmd(action: Int): ByteArray {
        require(action in 0..0xFF) { "action out of uint8 range: $action" }
        return byteArrayOf(CMD_SYSTEM_CTRL.toByte(), action.toByte())
    }

    // -------------------------------------------------------------------------
    // Hex Utilities (for Web-BLE / provision_keys.py paste interoperability)
    // -------------------------------------------------------------------------
    fun hexToBytes(hex: String): ByteArray {
        val clean = hex.trim().removePrefix("0x").removePrefix("0X")
            .replace(":", "").replace(" ", "").replace("-", "")
        require(clean.length % 2 == 0) { "Hex string must have even length: ${clean.length}" }
        return ByteArray(clean.length / 2) { i ->
            clean.substring(i * 2, i * 2 + 2).toInt(16).toByte()
        }
    }

    fun ByteArray.toHexString(): String = joinToString("") { "%02x".format(it) }
}
