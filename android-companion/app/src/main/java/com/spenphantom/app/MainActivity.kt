package com.spenphantom.app

import android.Manifest
import android.annotation.SuppressLint
import android.app.Activity
import android.app.NotificationChannel
import android.app.NotificationManager
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.le.ScanFilter
import android.companion.AssociationInfo
import android.companion.AssociationRequest
import android.companion.BluetoothLeDeviceFilter
import android.companion.CompanionDeviceManager
import android.content.Context
import android.content.Intent
import android.content.IntentSender
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import android.os.ParcelUuid
import android.provider.Settings
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.IntentSenderRequest
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.app.NotificationCompat
import androidx.core.content.ContextCompat
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.UUID
import java.util.concurrent.Executor
import java.util.regex.Pattern
import kotlin.math.pow
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch

// ---------------------------------------------------------------------------
// Dieter Rams Warm Architectural Daylight Palette
// ---------------------------------------------------------------------------
private val RamsBackground = Color(0xFFF4F3EF)
private val RamsSurface = Color(0xFFE6E4DD)
private val RamsSurfaceInset = Color(0xFFECEAE3)
private val RamsInk = Color(0xFF141413)
private val RamsInkMuted = Color(0xFF5A5954)
private val RamsHairline = Color(0xFFC9C6BC)
private val RamsSignalOrange = Color(0xFFEA580C)
private val RamsSignalGreen = Color(0xFF2E6F40)
private val RamsSignalAmber = Color(0xFFB45309)

private val RamsDaylightColorScheme = lightColorScheme(
    primary = RamsSignalOrange,
    onPrimary = RamsBackground,
    secondary = RamsInk,
    onSecondary = RamsBackground,
    background = RamsBackground,
    onBackground = RamsInk,
    surface = RamsSurface,
    onSurface = RamsInk,
    surfaceVariant = RamsSurfaceInset,
    onSurfaceVariant = RamsInkMuted,
    outline = RamsHairline
)

// ---------------------------------------------------------------------------
// S-Pen Phantom Vendor GATT Protocol Constants (50480001..0006)
// ---------------------------------------------------------------------------
object PhantomGattSpec {
    val SERVICE_UUID: UUID = UUID.fromString("50480001-5048-414E-544F-4D5350454E00")
    val CHAR_GESTURE_NOTIFY: UUID = UUID.fromString("50480002-5048-414E-544F-4D5350454E00")
    val CHAR_PROFILE_CONFIG: UUID = UUID.fromString("50480003-5048-414E-544F-4D5350454E00")
    val CHAR_FEEDBACK_CTRL: UUID = UUID.fromString("50480004-5048-414E-544F-4D5350454E00")
    val CHAR_TELEMETRY: UUID = UUID.fromString("50480005-5048-414E-544F-4D5350454E00")
    val CHAR_BEACON_PROV: UUID = UUID.fromString("50480006-5048-414E-544F-4D5350454E00")
    val CCCD_UUID: UUID = UUID.fromString("00002902-0000-1000-8000-00805F9B34FB")

    const val CMD_RING_BUZZER_START: Byte = 0x01
    const val CMD_RING_BUZZER_STOP: Byte = 0x02

    const val COMPANY_ID_APPLE_FIND_MY: String = "0x004C"
    const val SERVICE_UUID_GOOGLE_FMDN: String = "0xFEAA"

    fun decodeGestureOpcode(opcode: Int): String = when (opcode) {
        0x10 -> "SINGLE_CLICK"
        0x11 -> "DOUBLE_CLICK"
        0x12 -> "LONG_PRESS"
        0x20 -> "FLICK_UP"
        0x21 -> "FLICK_DOWN"
        0x22 -> "FLICK_LEFT"
        0x23 -> "FLICK_RIGHT"
        0x30 -> "CIRCLE_CW"
        0x31 -> "CIRCLE_CCW"
        else -> "CUSTOM_OP"
    }
}

// ---------------------------------------------------------------------------
// Domain State Models
// ---------------------------------------------------------------------------
enum class ConnectionState(val label: String) {
    DISCONNECTED("DISCONNECTED"),
    ASSOCIATING("ASSOCIATING"),
    CONNECTING("CONNECTING"),
    CONNECTED("CONNECTED"),
    SEPARATED("SEPARATED")
}

enum class BeaconState(val label: String) {
    UNPROVISIONED("UNPROVISIONED"),
    STANDBY("STANDBY"),
    BEACONING("BEACONING")
}

enum class AirActionProfile(val id: Byte, val label: String) {
    UNIVERSAL(0x00, "Universal"),
    SAMSUNG_NOTES(0x01, "Samsung Notes"),
    CAMERA(0x02, "Camera"),
    SLIDES(0x03, "Slides")
}

data class GestureEventEntry(
    val id: Long,
    val timestamp: String,
    val opcode: Int,
    val label: String,
    val confidencePct: Int
)

data class PhantomUiState(
    val connectionState: ConnectionState = ConnectionState.DISCONNECTED,
    val pairedDeviceName: String = "EJ-PX510 Phantom",
    val pairedAddress: String? = null,
    val vbatMv: Int = 3980,
    val socPct: Int = 82,
    val isCharging: Boolean = false,
    val firmwareVersion: String = "v1.0.0-nrf54l15",
    val rawRssiDbm: Int = -62,
    val filteredRssiDbm: Float = -62.0f,
    val estimatedDistanceMeters: Float = 1.33f,
    val isBuzzerRinging: Boolean = false,
    val separationAlertEnabled: Boolean = true,
    val appleFindMyState: BeaconState = BeaconState.UNPROVISIONED,
    val googleFindHubState: BeaconState = BeaconState.UNPROVISIONED,
    val activeProfile: AirActionProfile = AirActionProfile.UNIVERSAL,
    val accessibilityEnabled: Boolean = false,
    val gestureLog: List<GestureEventEntry> = defaultInitialGestureLog(),
    val statusNotice: String? = null
)

private fun defaultInitialGestureLog(): List<GestureEventEntry> = listOf(
    GestureEventEntry(1L, "--:--:--", 0x20, "FLICK_UP", 97),
    GestureEventEntry(2L, "--:--:--", 0x30, "CIRCLE_CW", 94),
    GestureEventEntry(3L, "--:--:--", 0x10, "SINGLE_CLICK", 99)
)

// ---------------------------------------------------------------------------
// 1D Scalar Kalman Filter for BLE RSSI Proximity Estimation
// ---------------------------------------------------------------------------
class RssiKalmanFilter(
    private val processNoiseQ: Float = 0.12f,
    private val measurementNoiseR: Float = 3.5f
) {
    private var estimate: Float? = null
    private var errorCovariance: Float = 1.0f

    fun update(measurementDbm: Float): Float {
        val current = estimate
        if (current == null) {
            estimate = measurementDbm
            errorCovariance = 1.0f
            return measurementDbm
        }
        val predictedError = errorCovariance + processNoiseQ
        val kalmanGain = predictedError / (predictedError + measurementNoiseR)
        val updated = current + kalmanGain * (measurementDbm - current)
        errorCovariance = (1.0f - kalmanGain) * predictedError
        estimate = updated
        return updated
    }

    fun reset() {
        estimate = null
        errorCovariance = 1.0f
    }

    companion object {
        private const val TX_POWER_AT_1M_DBM = -59.0
        private const val PATH_LOSS_EXPONENT = 2.4

        fun estimateDistanceMeters(filteredRssiDbm: Float): Float {
            val exponent = (TX_POWER_AT_1M_DBM - filteredRssiDbm.toDouble()) / (10.0 * PATH_LOSS_EXPONENT)
            return 10.0.pow(exponent).toFloat().coerceIn(0.10f, 30.0f)
        }

        fun proximityNormalized(filteredRssiDbm: Float): Float {
            return ((filteredRssiDbm + 95.0f) / 50.0f).coerceIn(0.0f, 1.0f)
        }

        fun proximityBand(distanceMeters: Float, connected: Boolean): String {
            if (!connected) return "STANDBY"
            return when {
                distanceMeters < 0.8f -> "IMMEDIATE"
                distanceMeters < 2.5f -> "NEAR"
                distanceMeters < 7.0f -> "FAR"
                else -> "EDGE"
            }
        }
    }
}

// ---------------------------------------------------------------------------
// BLE GATT Controller (Vendor Service 50480001..0006 + RSSI Polling)
// ---------------------------------------------------------------------------
class PhantomBleController(private val appContext: Context) {

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private val rssiFilter = RssiKalmanFilter()
    private val timeFormat = SimpleDateFormat("HH:mm:ss", Locale.US)

    private val _uiState = MutableStateFlow(PhantomUiState())
    val uiState: StateFlow<PhantomUiState> = _uiState.asStateFlow()

    private var bluetoothGatt: BluetoothGatt? = null
    private var rssiJob: Job? = null
    private var gestureSeq: Long = 100L

    private var charGestureNotify: BluetoothGattCharacteristic? = null
    private var charProfileConfig: BluetoothGattCharacteristic? = null
    private var charFeedbackCtrl: BluetoothGattCharacteristic? = null
    private var charTelemetry: BluetoothGattCharacteristic? = null

    private val gattCallback = object : BluetoothGattCallback() {
        @SuppressLint("MissingPermission")
        override fun onConnectionStateChange(gatt: BluetoothGatt, status: Int, newState: Int) {
            when (newState) {
                BluetoothProfile.STATE_CONNECTED -> {
                    rssiFilter.reset()
                    _uiState.update {
                        it.copy(
                            connectionState = ConnectionState.CONNECTED,
                            pairedAddress = gatt.device.address,
                            pairedDeviceName = gatt.device.name ?: it.pairedDeviceName,
                            statusNotice = null
                        )
                    }
                    if (hasBluetoothConnectPermission(appContext)) {
                        gatt.discoverServices()
                    }
                    startRssiPolling()
                }
                BluetoothProfile.STATE_DISCONNECTED -> {
                    stopRssiPolling()
                    val separated = _uiState.value.separationAlertEnabled &&
                        _uiState.value.connectionState == ConnectionState.CONNECTED
                    _uiState.update {
                        it.copy(
                            connectionState = if (separated) ConnectionState.SEPARATED else ConnectionState.DISCONNECTED,
                            isBuzzerRinging = false,
                            appleFindMyState = if (it.appleFindMyState == BeaconState.STANDBY) {
                                BeaconState.BEACONING
                            } else {
                                it.appleFindMyState
                            },
                            googleFindHubState = if (it.googleFindHubState == BeaconState.STANDBY) {
                                BeaconState.BEACONING
                            } else {
                                it.googleFindHubState
                            }
                        )
                    }
                    if (separated) {
                        postSeparationAlertNotification()
                    }
                }
            }
        }

        @SuppressLint("MissingPermission")
        override fun onServicesDiscovered(gatt: BluetoothGatt, status: Int) {
            if (status != BluetoothGatt.GATT_SUCCESS) return
            val service = gatt.getService(PhantomGattSpec.SERVICE_UUID) ?: return
            charGestureNotify = service.getCharacteristic(PhantomGattSpec.CHAR_GESTURE_NOTIFY)
            charProfileConfig = service.getCharacteristic(PhantomGattSpec.CHAR_PROFILE_CONFIG)
            charFeedbackCtrl = service.getCharacteristic(PhantomGattSpec.CHAR_FEEDBACK_CTRL)
            charTelemetry = service.getCharacteristic(PhantomGattSpec.CHAR_TELEMETRY)

            charGestureNotify?.let { enableNotifications(gatt, it) }
            charTelemetry?.let { telemetryChar ->
                if (hasBluetoothConnectPermission(appContext)) {
                    gatt.readCharacteristic(telemetryChar)
                }
            }
        }

        override fun onReadRemoteRssi(gatt: BluetoothGatt, rssi: Int, status: Int) {
            if (status != BluetoothGatt.GATT_SUCCESS) return
            val filtered = rssiFilter.update(rssi.toFloat())
            val distance = RssiKalmanFilter.estimateDistanceMeters(filtered)
            _uiState.update {
                it.copy(
                    rawRssiDbm = rssi,
                    filteredRssiDbm = filtered,
                    estimatedDistanceMeters = distance
                )
            }
        }

        override fun onCharacteristicRead(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            value: ByteArray,
            status: Int
        ) {
            if (status == BluetoothGatt.GATT_SUCCESS) {
                handleCharacteristicPayload(characteristic.uuid, value)
            }
        }

        @Deprecated("Deprecated in API 33")
        override fun onCharacteristicRead(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            status: Int
        ) {
            if (status == BluetoothGatt.GATT_SUCCESS && Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) {
                @Suppress("DEPRECATION")
                val bytes = characteristic.value ?: return
                handleCharacteristicPayload(characteristic.uuid, bytes)
            }
        }

        override fun onCharacteristicChanged(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            value: ByteArray
        ) {
            handleCharacteristicPayload(characteristic.uuid, value)
        }

        @Deprecated("Deprecated in API 33")
        override fun onCharacteristicChanged(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic
        ) {
            if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) {
                @Suppress("DEPRECATION")
                val bytes = characteristic.value ?: return
                handleCharacteristicPayload(characteristic.uuid, bytes)
            }
        }
    }

    @SuppressLint("MissingPermission")
    fun connectToDevice(device: BluetoothDevice) {
        if (!hasBluetoothConnectPermission(appContext)) {
            _uiState.update { it.copy(statusNotice = "BLUETOOTH_CONNECT permission required.") }
            return
        }
        bluetoothGatt?.close()
        _uiState.update {
            it.copy(
                connectionState = ConnectionState.CONNECTING,
                pairedAddress = device.address,
                pairedDeviceName = device.name ?: "S-Pen Phantom",
                statusNotice = null
            )
        }
        bluetoothGatt = device.connectGatt(
            appContext,
            false,
            gattCallback,
            BluetoothDevice.TRANSPORT_LE
        )
    }

    @SuppressLint("MissingPermission")
    fun connectByAddress(address: String) {
        val manager = appContext.getSystemService(Context.BLUETOOTH_SERVICE) as? BluetoothManager
        val adapter: BluetoothAdapter = manager?.adapter ?: return
        runCatching { adapter.getRemoteDevice(address) }
            .onSuccess { connectToDevice(it) }
    }

    fun toggleBuzzer() {
        val nextRinging = !_uiState.value.isBuzzerRinging
        val command = if (nextRinging) {
            PhantomGattSpec.CMD_RING_BUZZER_START
        } else {
            PhantomGattSpec.CMD_RING_BUZZER_STOP
        }
        writeCharacteristicPayload(charFeedbackCtrl, byteArrayOf(command))
        _uiState.update { it.copy(isBuzzerRinging = nextRinging) }
    }

    fun setSeparationAlert(enabled: Boolean) {
        _uiState.update { it.copy(separationAlertEnabled = enabled) }
    }

    fun selectProfile(profile: AirActionProfile) {
        writeCharacteristicPayload(charProfileConfig, byteArrayOf(profile.id))
        _uiState.update { it.copy(activeProfile = profile) }
    }

    fun updateAccessibilityStatus(enabled: Boolean) {
        _uiState.update { it.copy(accessibilityEnabled = enabled) }
    }

    fun setAssociatingState(active: Boolean, notice: String? = null) {
        _uiState.update {
            it.copy(
                connectionState = if (active) ConnectionState.ASSOCIATING else it.connectionState,
                statusNotice = notice
            )
        }
    }

    fun clearGestureLog() {
        _uiState.update { it.copy(gestureLog = emptyList()) }
    }

    private fun handleCharacteristicPayload(uuid: UUID, payload: ByteArray) {
        when (uuid) {
            PhantomGattSpec.CHAR_GESTURE_NOTIFY -> {
                if (payload.isEmpty()) return
                val opcode = payload[0].toInt() and 0xFF
                val confidence = if (payload.size >= 2) {
                    (payload[1].toInt() and 0xFF).coerceIn(0, 100)
                } else {
                    100
                }
                val entry = GestureEventEntry(
                    id = ++gestureSeq,
                    timestamp = timeFormat.format(Date()),
                    opcode = opcode,
                    label = PhantomGattSpec.decodeGestureOpcode(opcode),
                    confidencePct = confidence
                )
                _uiState.update { state ->
                    state.copy(gestureLog = (listOf(entry) + state.gestureLog).take(40))
                }
            }
            PhantomGattSpec.CHAR_TELEMETRY -> {
                if (payload.size < 5) return
                val buf = ByteBuffer.wrap(payload).order(ByteOrder.LITTLE_ENDIAN)
                val vbatMv = buf.short.toInt() and 0xFFFF
                val soc = (buf.get().toInt() and 0xFF).coerceIn(0, 100)
                val flags = buf.get().toInt() and 0xFF
                val beaconFlags = buf.get().toInt() and 0xFF
                val fw = if (payload.size > 5) {
                    String(payload, 5, payload.size - 5, Charsets.UTF_8).trim('\u0000', ' ')
                } else {
                    _uiState.value.firmwareVersion
                }
                val connected = _uiState.value.connectionState == ConnectionState.CONNECTED
                _uiState.update {
                    it.copy(
                        vbatMv = vbatMv,
                        socPct = soc,
                        isCharging = (flags and 0x01) != 0,
                        appleFindMyState = decodeBeaconFlag(beaconFlags and 0x03, connected),
                        googleFindHubState = decodeBeaconFlag((beaconFlags shr 2) and 0x03, connected),
                        firmwareVersion = fw.ifBlank { it.firmwareVersion }
                    )
                }
            }
        }
    }

    private fun decodeBeaconFlag(bits: Int, connected: Boolean): BeaconState = when (bits) {
        0 -> BeaconState.UNPROVISIONED
        1 -> if (connected) BeaconState.STANDBY else BeaconState.BEACONING
        else -> BeaconState.BEACONING
    }

    @SuppressLint("MissingPermission")
    private fun enableNotifications(gatt: BluetoothGatt, characteristic: BluetoothGattCharacteristic) {
        if (!hasBluetoothConnectPermission(appContext)) return
        gatt.setCharacteristicNotification(characteristic, true)
        val cccd = characteristic.getDescriptor(PhantomGattSpec.CCCD_UUID) ?: return
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            gatt.writeDescriptor(cccd, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE)
        } else {
            @Suppress("DEPRECATION")
            cccd.value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
            @Suppress("DEPRECATION")
            gatt.writeDescriptor(cccd)
        }
    }

    @SuppressLint("MissingPermission")
    private fun writeCharacteristicPayload(
        characteristic: BluetoothGattCharacteristic?,
        payload: ByteArray
    ) {
        val gatt = bluetoothGatt ?: return
        val target = characteristic ?: return
        if (!hasBluetoothConnectPermission(appContext)) return
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            gatt.writeCharacteristic(
                target,
                payload,
                BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
            )
        } else {
            @Suppress("DEPRECATION")
            target.value = payload
            @Suppress("DEPRECATION")
            gatt.writeCharacteristic(target)
        }
    }

    @SuppressLint("MissingPermission")
    private fun startRssiPolling() {
        stopRssiPolling()
        rssiJob = scope.launch {
            while (isActive) {
                if (hasBluetoothConnectPermission(appContext)) {
                    bluetoothGatt?.readRemoteRssi()
                }
                delay(750L)
            }
        }
    }

    private fun stopRssiPolling() {
        rssiJob?.cancel()
        rssiJob = null
    }

    private fun postSeparationAlertNotification() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU &&
            ContextCompat.checkSelfPermission(
                appContext,
                Manifest.permission.POST_NOTIFICATIONS
            ) != PackageManager.PERMISSION_GRANTED
        ) {
            return
        }
        val nm = appContext.getSystemService(Context.NOTIFICATION_SERVICE) as? NotificationManager
            ?: return
        val channelId = "spen_phantom_separation"
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val channel = NotificationChannel(
                channelId,
                "S-Pen Separation Alerts",
                NotificationManager.IMPORTANCE_HIGH
            )
            nm.createNotificationChannel(channel)
        }
        val notification = NotificationCompat.Builder(appContext, channelId)
            .setSmallIcon(android.R.drawable.stat_sys_data_bluetooth)
            .setContentTitle("S-Pen Phantom Separated")
            .setContentText("BLE link lost. Find My (0x004C) and Find Hub (0xFEAA) beacons active.")
            .setPriority(NotificationCompat.PRIORITY_HIGH)
            .setAutoCancel(true)
            .build()
        nm.notify(4001, notification)
    }

    @SuppressLint("MissingPermission")
    fun release() {
        stopRssiPolling()
        if (hasBluetoothConnectPermission(appContext)) {
            bluetoothGatt?.disconnect()
            bluetoothGatt?.close()
        }
        bluetoothGatt = null
        scope.cancel()
    }
}

// ---------------------------------------------------------------------------
// Permission & Accessibility Helpers
// ---------------------------------------------------------------------------
private fun requiredRuntimePermissions(): Array<String> = buildList {
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
        add(Manifest.permission.BLUETOOTH_SCAN)
        add(Manifest.permission.BLUETOOTH_CONNECT)
    } else {
        add(Manifest.permission.ACCESS_FINE_LOCATION)
    }
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
        add(Manifest.permission.POST_NOTIFICATIONS)
    }
}.toTypedArray()

private fun hasAllRequiredPermissions(context: Context): Boolean =
    requiredRuntimePermissions().all { perm ->
        ContextCompat.checkSelfPermission(context, perm) == PackageManager.PERMISSION_GRANTED
    }

private fun hasBluetoothConnectPermission(context: Context): Boolean =
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
        ContextCompat.checkSelfPermission(
            context,
            Manifest.permission.BLUETOOTH_CONNECT
        ) == PackageManager.PERMISSION_GRANTED
    } else {
        true
    }

private fun isAppAccessibilityServiceEnabled(context: Context): Boolean {
    val enabledServices = Settings.Secure.getString(
        context.contentResolver,
        Settings.Secure.ENABLED_ACCESSIBILITY_SERVICES
    ) ?: return false
    return enabledServices.split(':').any { entry ->
        entry.startsWith(context.packageName, ignoreCase = true)
    }
}

// ---------------------------------------------------------------------------
// MainActivity (Jetpack Compose Material3 — Dieter Rams Daylight)
// ---------------------------------------------------------------------------
class MainActivity : ComponentActivity() {

    private lateinit var bleController: PhantomBleController

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        bleController = PhantomBleController(applicationContext)

        setContent {
            MaterialTheme(colorScheme = RamsDaylightColorScheme) {
                PhantomCompanionScreen(
                    controller = bleController,
                    hostLifecycle = lifecycle,
                    onRequestCompanionAssociation = { onIntentSender ->
                        startCompanionAssociation(onIntentSender)
                    }
                )
            }
        }
    }

    private fun startCompanionAssociation(onIntentSender: (IntentSender) -> Unit) {
        val cdm = getSystemService(Context.COMPANION_DEVICE_SERVICE) as? CompanionDeviceManager
        if (cdm == null) {
            bleController.setAssociatingState(false, "CompanionDeviceManager unavailable on this device.")
            return
        }

        val scanFilter = ScanFilter.Builder()
            .setServiceUuid(ParcelUuid(PhantomGattSpec.SERVICE_UUID))
            .build()

        val deviceFilter = BluetoothLeDeviceFilter.Builder()
            .setScanFilter(scanFilter)
            .setNamePattern(Pattern.compile(".*Phantom.*", Pattern.CASE_INSENSITIVE))
            .build()

        val request = AssociationRequest.Builder()
            .addDeviceFilter(deviceFilter)
            .setSingleDevice(false)
            .build()

        bleController.setAssociatingState(true, null)

        val callback = object : CompanionDeviceManager.Callback() {
            override fun onAssociationPending(intentSender: IntentSender) {
                onIntentSender(intentSender)
            }

            @Deprecated("Deprecated in API 33")
            override fun onDeviceFound(chooserLauncher: IntentSender) {
                onIntentSender(chooserLauncher)
            }

            override fun onAssociationCreated(associationInfo: AssociationInfo) {
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                    val mac = associationInfo.deviceMacAddress?.toString()
                    if (!mac.isNullOrBlank()) {
                        bleController.connectByAddress(mac)
                    }
                }
            }

            override fun onFailure(error: CharSequence?) {
                bleController.setAssociatingState(
                    false,
                    error?.toString() ?: "Companion association cancelled."
                )
            }
        }

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            val mainExecutor: Executor = ContextCompat.getMainExecutor(this)
            cdm.associate(request, mainExecutor, callback)
        } else {
            @Suppress("DEPRECATION")
            cdm.associate(request, callback, null)
        }
    }

    override fun onDestroy() {
        super.onDestroy()
        bleController.release()
    }
}

// ---------------------------------------------------------------------------
// Root Composable Screen (Responsive Tab S9 FE+ Landscape & Portrait)
// ---------------------------------------------------------------------------
@Composable
private fun PhantomCompanionScreen(
    controller: PhantomBleController,
    hostLifecycle: Lifecycle,
    onRequestCompanionAssociation: ((IntentSender) -> Unit) -> Unit
) {
    val context = LocalContext.current
    val uiState by controller.uiState.collectAsState()
    var permissionsGranted by remember { mutableStateOf(hasAllRequiredPermissions(context)) }

    val permissionLauncher = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.RequestMultiplePermissions()
    ) { results ->
        permissionsGranted = results.values.all { it } || hasAllRequiredPermissions(context)
    }

    val companionLauncher = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.StartIntentSenderForResult()
    ) { result ->
        if (result.resultCode == Activity.RESULT_OK && result.data != null) {
            val device: BluetoothDevice? = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                result.data?.getParcelableExtra(
                    CompanionDeviceManager.EXTRA_DEVICE,
                    BluetoothDevice::class.java
                )
            } else {
                @Suppress("DEPRECATION")
                result.data?.getParcelableExtra(CompanionDeviceManager.EXTRA_DEVICE)
            }
            if (device != null) {
                controller.connectToDevice(device)
            } else {
                controller.setAssociatingState(false, null)
            }
        } else {
            controller.setAssociatingState(false, null)
        }
    }

    LaunchedEffect(Unit) {
        if (!permissionsGranted) {
            permissionLauncher.launch(requiredRuntimePermissions())
        }
        controller.updateAccessibilityStatus(isAppAccessibilityServiceEnabled(context))
    }

    DisposableEffect(hostLifecycle) {
        val observer = LifecycleEventObserver { _, event ->
            if (event == Lifecycle.Event.ON_RESUME) {
                permissionsGranted = hasAllRequiredPermissions(context)
                controller.updateAccessibilityStatus(isAppAccessibilityServiceEnabled(context))
            }
        }
        hostLifecycle.addObserver(observer)
        onDispose { hostLifecycle.removeObserver(observer) }
    }

    val launchPairFlow: () -> Unit = {
        if (!hasAllRequiredPermissions(context)) {
            permissionLauncher.launch(requiredRuntimePermissions())
        } else {
            onRequestCompanionAssociation { sender ->
                companionLauncher.launch(IntentSenderRequest.Builder(sender).build())
            }
        }
    }

    Surface(
        modifier = Modifier.fillMaxSize(),
        color = RamsBackground
    ) {
        BoxWithConstraints(
            modifier = Modifier
                .fillMaxSize()
                .statusBarsPadding()
                .padding(horizontal = 20.dp, vertical = 16.dp)
        ) {
            val isLandscapeTablet = maxWidth >= 720.dp

            Column(
                modifier = Modifier
                    .fillMaxSize()
                    .verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(16.dp)
            ) {
                if (!permissionsGranted) {
                    PermissionBanner(
                        onGrantClick = { permissionLauncher.launch(requiredRuntimePermissions()) }
                    )
                }

                TopStatusHeader(
                    state = uiState,
                    onPairClick = launchPairFlow
                )

                if (isLandscapeTablet) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(16.dp),
                        verticalAlignment = Alignment.Top
                    ) {
                        FindMySPenCard(
                            state = uiState,
                            onToggleBuzzer = controller::toggleBuzzer,
                            onToggleSeparationAlert = controller::setSeparationAlert,
                            modifier = Modifier.weight(1f)
                        )
                        AirActionsCard(
                            state = uiState,
                            onSelectProfile = controller::selectProfile,
                            onOpenAccessibility = {
                                context.startActivity(Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS))
                            },
                            onClearLog = controller::clearGestureLog,
                            modifier = Modifier.weight(1f)
                        )
                    }
                } else {
                    FindMySPenCard(
                        state = uiState,
                        onToggleBuzzer = controller::toggleBuzzer,
                        onToggleSeparationAlert = controller::setSeparationAlert,
                        modifier = Modifier.fillMaxWidth()
                    )
                    AirActionsCard(
                        state = uiState,
                        onSelectProfile = controller::selectProfile,
                        onOpenAccessibility = {
                            context.startActivity(Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS))
                        },
                        onClearLog = controller::clearGestureLog,
                        modifier = Modifier.fillMaxWidth()
                    )
                }

                Spacer(modifier = Modifier.height(12.dp))
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Runtime Permission Banner (Android 12-15+)
// ---------------------------------------------------------------------------
@Composable
private fun PermissionBanner(onGrantClick: () -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .background(RamsSurfaceInset, RoundedCornerShape(4.dp))
            .border(1.dp, RamsSignalOrange, RoundedCornerShape(4.dp))
            .padding(horizontal = 16.dp, vertical = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.SpaceBetween
    ) {
        Column(modifier = Modifier.weight(1f)) {
            Text(
                text = "RUNTIME PERMISSIONS REQUIRED",
                color = RamsSignalOrange,
                fontFamily = FontFamily.Monospace,
                fontSize = 11.sp,
                fontWeight = FontWeight.Bold,
                letterSpacing = 1.sp
            )
            Spacer(modifier = Modifier.height(2.dp))
            Text(
                text = "Grant BLUETOOTH_SCAN, BLUETOOTH_CONNECT, and POST_NOTIFICATIONS for BLE telemetry and separation alerts.",
                color = RamsInk,
                fontSize = 13.sp
            )
        }
        Spacer(modifier = Modifier.width(12.dp))
        Button(
            onClick = onGrantClick,
            shape = RoundedCornerShape(4.dp),
            colors = ButtonDefaults.buttonColors(
                containerColor = RamsSignalOrange,
                contentColor = RamsBackground
            ),
            contentPadding = PaddingValues(horizontal = 14.dp, vertical = 8.dp)
        ) {
            Text(
                text = "GRANT",
                fontFamily = FontFamily.Monospace,
                fontSize = 12.sp,
                fontWeight = FontWeight.Bold
            )
        }
    }
}

// ---------------------------------------------------------------------------
// Section 1: Top Status Header
// ---------------------------------------------------------------------------
@Composable
private fun TopStatusHeader(
    state: PhantomUiState,
    onPairClick: () -> Unit
) {
    val badgeColor = when (state.connectionState) {
        ConnectionState.CONNECTED -> RamsSignalGreen
        ConnectionState.CONNECTING, ConnectionState.ASSOCIATING -> RamsSignalAmber
        ConnectionState.SEPARATED -> RamsSignalOrange
        ConnectionState.DISCONNECTED -> RamsInkMuted
    }

    Column(
        modifier = Modifier
            .fillMaxWidth()
            .background(RamsSurface, RoundedCornerShape(4.dp))
            .border(1.dp, RamsHairline, RoundedCornerShape(4.dp))
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween
        ) {
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    text = "S-PEN PHANTOM / EJ-PX510",
                    color = RamsInk,
                    fontSize = 18.sp,
                    fontWeight = FontWeight.SemiBold,
                    letterSpacing = 0.4.sp
                )
                Spacer(modifier = Modifier.height(4.dp))
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    StatusIndicatorDot(color = badgeColor)
                    Text(
                        text = state.connectionState.label,
                        color = badgeColor,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 12.sp,
                        fontWeight = FontWeight.Bold
                    )
                    if (!state.pairedAddress.isNullOrBlank()) {
                        Text(
                            text = state.pairedAddress,
                            color = RamsInkMuted,
                            fontFamily = FontFamily.Monospace,
                            fontSize = 11.sp
                        )
                    }
                }
            }

            Button(
                onClick = onPairClick,
                shape = RoundedCornerShape(4.dp),
                colors = ButtonDefaults.buttonColors(
                    containerColor = RamsInk,
                    contentColor = RamsBackground
                ),
                contentPadding = PaddingValues(horizontal = 16.dp, vertical = 10.dp)
            ) {
                Text(
                    text = "PAIR / ASSOCIATE S PEN",
                    fontFamily = FontFamily.Monospace,
                    fontSize = 12.sp,
                    fontWeight = FontWeight.Bold,
                    letterSpacing = 0.5.sp
                )
            }
        }

        HorizontalDivider(thickness = 1.dp, color = RamsHairline)

        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(16.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            TelemetryReadoutCell(
                label = "VBAT",
                value = "${state.vbatMv} mV",
                modifier = Modifier.weight(1f)
            )
            TelemetryReadoutCell(
                label = "SOC",
                value = "${state.socPct}%",
                modifier = Modifier.weight(1f)
            )
            TelemetryReadoutCell(
                label = "POWER",
                value = if (state.isCharging) "CHARGING" else "DISCHARGING",
                accent = state.isCharging,
                modifier = Modifier.weight(1.2f)
            )
            TelemetryReadoutCell(
                label = "FIRMWARE",
                value = state.firmwareVersion,
                modifier = Modifier.weight(1.4f)
            )
        }

        if (!state.statusNotice.isNullOrBlank()) {
            Text(
                text = state.statusNotice,
                color = RamsSignalOrange,
                fontFamily = FontFamily.Monospace,
                fontSize = 11.sp
            )
        }
    }
}

@Composable
private fun TelemetryReadoutCell(
    label: String,
    value: String,
    modifier: Modifier = Modifier,
    accent: Boolean = false
) {
    Column(modifier = modifier) {
        Text(
            text = label,
            color = RamsInkMuted,
            fontFamily = FontFamily.Monospace,
            fontSize = 10.sp,
            letterSpacing = 0.8.sp
        )
        Spacer(modifier = Modifier.height(2.dp))
        Text(
            text = value,
            color = if (accent) RamsSignalOrange else RamsInk,
            fontFamily = FontFamily.Monospace,
            fontSize = 14.sp,
            fontWeight = FontWeight.Medium,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis
        )
    }
}

// ---------------------------------------------------------------------------
// Section 2: Find My S Pen Card
// ---------------------------------------------------------------------------
@Composable
private fun FindMySPenCard(
    state: PhantomUiState,
    onToggleBuzzer: () -> Unit,
    onToggleSeparationAlert: (Boolean) -> Unit,
    modifier: Modifier = Modifier
) {
    val proximityFraction = RssiKalmanFilter.proximityNormalized(state.filteredRssiDbm)
    val band = RssiKalmanFilter.proximityBand(
        distanceMeters = state.estimatedDistanceMeters,
        connected = state.connectionState == ConnectionState.CONNECTED
    )

    Column(
        modifier = modifier
            .background(RamsSurface, RoundedCornerShape(4.dp))
            .border(1.dp, RamsHairline, RoundedCornerShape(4.dp))
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                text = "FIND MY S PEN",
                color = RamsInk,
                fontFamily = FontFamily.Monospace,
                fontSize = 13.sp,
                fontWeight = FontWeight.Bold,
                letterSpacing = 1.sp
            )
            Text(
                text = band,
                color = RamsSignalOrange,
                fontFamily = FontFamily.Monospace,
                fontSize = 11.sp,
                fontWeight = FontWeight.Bold
            )
        }

        HorizontalDivider(thickness = 1.dp, color = RamsHairline)

        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.Bottom
            ) {
                Column {
                    Text(
                        text = "KALMAN PROXIMITY RADAR",
                        color = RamsInkMuted,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 10.sp,
                        letterSpacing = 0.8.sp
                    )
                    Text(
                        text = String.format(Locale.US, "%.2f m", state.estimatedDistanceMeters),
                        color = RamsInk,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 28.sp,
                        fontWeight = FontWeight.SemiBold
                    )
                }
                Column(horizontalAlignment = Alignment.End) {
                    Text(
                        text = String.format(Locale.US, "KF %.1f dBm", state.filteredRssiDbm),
                        color = RamsInk,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 13.sp,
                        fontWeight = FontWeight.Medium
                    )
                    Text(
                        text = "RAW ${state.rawRssiDbm} dBm",
                        color = RamsInkMuted,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 11.sp
                    )
                }
            }

            KalmanProximityRadarBar(
                fraction = proximityFraction,
                modifier = Modifier
                    .fillMaxWidth()
                    .height(22.dp)
            )
        }

        Button(
            onClick = onToggleBuzzer,
            modifier = Modifier
                .fillMaxWidth()
                .height(52.dp),
            shape = RoundedCornerShape(4.dp),
            colors = ButtonDefaults.buttonColors(
                containerColor = if (state.isBuzzerRinging) RamsInk else RamsSignalOrange,
                contentColor = RamsBackground
            )
        ) {
            Text(
                text = if (state.isBuzzerRinging) {
                    "STOP BUZZER (CMD 0x02)"
                } else {
                    "RING BUZZER 4 KHZ (CMD 0x01)"
                },
                fontFamily = FontFamily.Monospace,
                fontSize = 13.sp,
                fontWeight = FontWeight.Bold,
                letterSpacing = 0.8.sp
            )
        }

        Row(
            modifier = Modifier
                .fillMaxWidth()
                .background(RamsSurfaceInset, RoundedCornerShape(4.dp))
                .border(1.dp, RamsHairline, RoundedCornerShape(4.dp))
                .padding(horizontal = 12.dp, vertical = 8.dp),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    text = "Separation Alert",
                    color = RamsInk,
                    fontSize = 14.sp,
                    fontWeight = FontWeight.Medium
                )
                Text(
                    text = "Notify when BLE link drops outside range",
                    color = RamsInkMuted,
                    fontSize = 12.sp
                )
            }
            Switch(
                checked = state.separationAlertEnabled,
                onCheckedChange = onToggleSeparationAlert,
                colors = SwitchDefaults.colors(
                    checkedThumbColor = RamsBackground,
                    checkedTrackColor = RamsSignalOrange,
                    uncheckedThumbColor = RamsInk,
                    uncheckedTrackColor = RamsSurface,
                    uncheckedBorderColor = RamsHairline
                )
            )
        }

        Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
            Text(
                text = "OFFLINE TRACKING BEACONS",
                color = RamsInkMuted,
                fontFamily = FontFamily.Monospace,
                fontSize = 10.sp,
                letterSpacing = 0.8.sp
            )
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                BeaconStatusPill(
                    title = "Apple Find My",
                    protocolId = PhantomGattSpec.COMPANY_ID_APPLE_FIND_MY,
                    beaconState = state.appleFindMyState,
                    modifier = Modifier.weight(1f)
                )
                BeaconStatusPill(
                    title = "Google Find Hub",
                    protocolId = PhantomGattSpec.SERVICE_UUID_GOOGLE_FMDN,
                    beaconState = state.googleFindHubState,
                    modifier = Modifier.weight(1f)
                )
            }
        }
    }
}

@Composable
private fun KalmanProximityRadarBar(
    fraction: Float,
    modifier: Modifier = Modifier
) {
    Canvas(modifier = modifier) {
        val segments = 24
        val gap = 4.dp.toPx()
        val segWidth = (size.width - gap * (segments - 1)) / segments
        val activeSegments = (fraction * segments).toInt().coerceIn(0, segments)

        for (i in 0 until segments) {
            val left = i * (segWidth + gap)
            val isActive = i < activeSegments
            val color = when {
                !isActive -> Color(0xFFD5D2C8)
                i >= (segments * 0.75f).toInt() -> RamsSignalOrange
                else -> RamsInk
            }
            drawRoundRect(
                color = color,
                topLeft = Offset(left, 0f),
                size = Size(segWidth, size.height),
                cornerRadius = CornerRadius(2.dp.toPx(), 2.dp.toPx())
            )
        }
    }
}

@Composable
private fun BeaconStatusPill(
    title: String,
    protocolId: String,
    beaconState: BeaconState,
    modifier: Modifier = Modifier
) {
    val dotColor = when (beaconState) {
        BeaconState.BEACONING -> RamsSignalOrange
        BeaconState.STANDBY -> RamsSignalGreen
        BeaconState.UNPROVISIONED -> RamsInkMuted
    }

    Column(
        modifier = modifier
            .background(RamsSurfaceInset, RoundedCornerShape(4.dp))
            .border(1.dp, RamsHairline, RoundedCornerShape(4.dp))
            .padding(horizontal = 10.dp, vertical = 8.dp),
        verticalArrangement = Arrangement.spacedBy(4.dp)
    ) {
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween,
            modifier = Modifier.fillMaxWidth()
        ) {
            Text(
                text = title,
                color = RamsInk,
                fontSize = 12.sp,
                fontWeight = FontWeight.Medium,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis
            )
            Text(
                text = protocolId,
                color = RamsInkMuted,
                fontFamily = FontFamily.Monospace,
                fontSize = 10.sp
            )
        }
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            StatusIndicatorDot(color = dotColor)
            Text(
                text = beaconState.label,
                color = dotColor,
                fontFamily = FontFamily.Monospace,
                fontSize = 10.sp,
                fontWeight = FontWeight.Bold
            )
        }
    }
}

// ---------------------------------------------------------------------------
// Section 3: Air Actions Card
// ---------------------------------------------------------------------------
@Composable
private fun AirActionsCard(
    state: PhantomUiState,
    onSelectProfile: (AirActionProfile) -> Unit,
    onOpenAccessibility: () -> Unit,
    onClearLog: () -> Unit,
    modifier: Modifier = Modifier
) {
    Column(
        modifier = modifier
            .background(RamsSurface, RoundedCornerShape(4.dp))
            .border(1.dp, RamsHairline, RoundedCornerShape(4.dp))
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                text = "AIR ACTIONS",
                color = RamsInk,
                fontFamily = FontFamily.Monospace,
                fontSize = 13.sp,
                fontWeight = FontWeight.Bold,
                letterSpacing = 1.sp
            )
            Text(
                text = "LSM6DSV16X / GATT 50480002",
                color = RamsInkMuted,
                fontFamily = FontFamily.Monospace,
                fontSize = 10.sp
            )
        }

        HorizontalDivider(thickness = 1.dp, color = RamsHairline)

        Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
            Text(
                text = "ACTIVE PROFILE",
                color = RamsInkMuted,
                fontFamily = FontFamily.Monospace,
                fontSize = 10.sp,
                letterSpacing = 0.8.sp
            )
            ProfileSegmentedSelector(
                selected = state.activeProfile,
                onSelect = onSelectProfile
            )
        }

        Row(
            modifier = Modifier
                .fillMaxWidth()
                .background(RamsSurfaceInset, RoundedCornerShape(4.dp))
                .border(1.dp, RamsHairline, RoundedCornerShape(4.dp))
                .padding(horizontal = 12.dp, vertical = 10.dp),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    text = "Accessibility Gesture Bridge",
                    color = RamsInk,
                    fontSize = 13.sp,
                    fontWeight = FontWeight.Medium
                )
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(6.dp)
                ) {
                    val statusColor = if (state.accessibilityEnabled) RamsSignalGreen else RamsSignalOrange
                    StatusIndicatorDot(color = statusColor)
                    Text(
                        text = if (state.accessibilityEnabled) "SERVICE ENABLED" else "PERMISSION REQUIRED",
                        color = statusColor,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 11.sp,
                        fontWeight = FontWeight.Bold
                    )
                }
            }
            OutlinedButton(
                onClick = onOpenAccessibility,
                shape = RoundedCornerShape(4.dp),
                border = BorderStroke(1.dp, RamsInk),
                contentPadding = PaddingValues(horizontal = 12.dp, vertical = 6.dp)
            ) {
                Text(
                    text = if (state.accessibilityEnabled) "SETTINGS" else "ENABLE",
                    color = RamsInk,
                    fontFamily = FontFamily.Monospace,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.Bold
                )
            }
        }

        Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Text(
                    text = "LIVE GESTURE EVENT LOG (0x10..0x31)",
                    color = RamsInkMuted,
                    fontFamily = FontFamily.Monospace,
                    fontSize = 10.sp,
                    letterSpacing = 0.8.sp
                )
                Text(
                    text = "CLEAR",
                    color = RamsSignalOrange,
                    fontFamily = FontFamily.Monospace,
                    fontSize = 10.sp,
                    fontWeight = FontWeight.Bold,
                    modifier = Modifier.clickable(onClick = onClearLog)
                )
            }

            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(RamsBackground, RoundedCornerShape(4.dp))
                    .border(1.dp, RamsHairline, RoundedCornerShape(4.dp))
            ) {
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(RamsSurfaceInset)
                        .padding(horizontal = 10.dp, vertical = 6.dp)
                ) {
                    Text(
                        text = "TIME",
                        color = RamsInkMuted,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 10.sp,
                        modifier = Modifier.width(66.dp)
                    )
                    Text(
                        text = "OP",
                        color = RamsInkMuted,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 10.sp,
                        modifier = Modifier.width(42.dp)
                    )
                    Text(
                        text = "GESTURE",
                        color = RamsInkMuted,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 10.sp,
                        modifier = Modifier.weight(1f)
                    )
                    Text(
                        text = "CONF",
                        color = RamsInkMuted,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 10.sp
                    )
                }
                HorizontalDivider(thickness = 1.dp, color = RamsHairline)

                if (state.gestureLog.isEmpty()) {
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .height(120.dp),
                        contentAlignment = Alignment.Center
                    ) {
                        Text(
                            text = "AWAITING GESTURE FRAMES...",
                            color = RamsInkMuted,
                            fontFamily = FontFamily.Monospace,
                            fontSize = 11.sp
                        )
                    }
                } else {
                    LazyColumn(
                        modifier = Modifier
                            .fillMaxWidth()
                            .heightIn(min = 140.dp, max = 210.dp)
                    ) {
                        items(state.gestureLog, key = { it.id }) { event ->
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .padding(horizontal = 10.dp, vertical = 7.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Text(
                                    text = event.timestamp,
                                    color = RamsInkMuted,
                                    fontFamily = FontFamily.Monospace,
                                    fontSize = 11.sp,
                                    modifier = Modifier.width(66.dp)
                                )
                                Text(
                                    text = String.format(Locale.US, "0x%02X", event.opcode),
                                    color = RamsSignalOrange,
                                    fontFamily = FontFamily.Monospace,
                                    fontSize = 11.sp,
                                    fontWeight = FontWeight.Bold,
                                    modifier = Modifier.width(42.dp)
                                )
                                Text(
                                    text = event.label,
                                    color = RamsInk,
                                    fontFamily = FontFamily.Monospace,
                                    fontSize = 11.sp,
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis,
                                    modifier = Modifier.weight(1f)
                                )
                                Text(
                                    text = "${event.confidencePct}%",
                                    color = RamsInk,
                                    fontFamily = FontFamily.Monospace,
                                    fontSize = 11.sp,
                                    fontWeight = FontWeight.SemiBold
                                )
                            }
                            HorizontalDivider(thickness = 1.dp, color = RamsHairline.copy(alpha = 0.5f))
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun ProfileSegmentedSelector(
    selected: AirActionProfile,
    onSelect: (AirActionProfile) -> Unit
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .height(IntrinsicSize.Min)
            .clip(RoundedCornerShape(4.dp))
            .border(1.dp, RamsHairline, RoundedCornerShape(4.dp))
            .background(RamsSurfaceInset)
    ) {
        AirActionProfile.entries.forEachIndexed { index, profile ->
            val isSelected = profile == selected
            Box(
                modifier = Modifier
                    .weight(1f)
                    .fillMaxHeight()
                    .background(if (isSelected) RamsInk else Color.Transparent)
                    .clickable { onSelect(profile) }
                    .padding(vertical = 10.dp, horizontal = 4.dp),
                contentAlignment = Alignment.Center
            ) {
                Column(horizontalAlignment = Alignment.CenterHorizontally) {
                    Text(
                        text = profile.label,
                        color = if (isSelected) RamsBackground else RamsInk,
                        fontSize = 11.sp,
                        fontWeight = if (isSelected) FontWeight.Bold else FontWeight.Medium,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                    if (isSelected) {
                        Spacer(modifier = Modifier.height(3.dp))
                        Box(
                            modifier = Modifier
                                .width(18.dp)
                                .height(2.dp)
                                .background(RamsSignalOrange)
                        )
                    }
                }
            }
            if (index < AirActionProfile.entries.lastIndex) {
                Box(
                    modifier = Modifier
                        .width(1.dp)
                        .fillMaxHeight()
                        .background(RamsHairline)
                )
            }
        }
    }
}

@Composable
private fun StatusIndicatorDot(color: Color) {
    Canvas(modifier = Modifier.size(8.dp)) {
        drawCircle(color = color)
    }
}
