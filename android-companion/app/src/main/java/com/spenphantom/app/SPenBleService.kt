package com.spenphantom.app

import android.Manifest
import android.annotation.SuppressLint
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.companion.AssociationInfo
import android.companion.CompanionDeviceService
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import android.util.Log
import androidx.core.app.NotificationCompat
import androidx.core.content.ContextCompat
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.channels.BufferOverflow
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.SharedFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asSharedFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import java.lang.ref.WeakReference
import java.util.ArrayDeque
import java.util.UUID

/**
 * Connection lifecycle states exposed on [SPenConnectionBus.connectionState].
 */
enum class ConnectionState {
    DISCONNECTED,
    CONNECTING,
    CONNECTED,
    DISCOVERING,
    READY,
    RECONNECTING,
}

/**
 * Decoded Air Actions / gesture event packet received from EVENT_TX.
 */
data class EventPacket(
    val gestureCode: Int,
    val confidence: Int,
    val timestampMs: Long,
    val rawPayload: ByteArray,
) {
    override fun equals(other: Any?): Boolean {
        if (this === other) return true
        if (other !is EventPacket) return false
        return gestureCode == other.gestureCode &&
            confidence == other.confidence &&
            timestampMs == other.timestampMs &&
            rawPayload.contentEquals(other.rawPayload)
    }

    override fun hashCode(): Int {
        var result = gestureCode
        result = 31 * result + confidence
        result = 31 * result + timestampMs.hashCode()
        result = 31 * result + rawPayload.contentHashCode()
        return result
    }
}

/**
 * Decoded device telemetry packet received from STATUS.
 */
data class StatusPacket(
    val batteryMv: Int,
    val batterySocPct: Int,
    val isCharging: Boolean,
    val buzzerEnabled: Boolean,
    val imuActive120Hz: Boolean,
    val beaconMask: Int,
    val receivedAtMs: Long = System.currentTimeMillis(),
)

/**
 * Process-wide reactive event bus shared by [SPenBleService], [MainActivity],
 * and [AirActionsAccessibilityService].
 */
object SPenConnectionBus {

    private val _connectionState = MutableStateFlow(ConnectionState.DISCONNECTED)
    val connectionState: StateFlow<ConnectionState> = _connectionState.asStateFlow()

    private val _connectedDeviceAddress = MutableStateFlow<String?>(null)
    val connectedDeviceAddress: StateFlow<String?> = _connectedDeviceAddress.asStateFlow()

    private val _latestStatus = MutableStateFlow<StatusPacket?>(null)
    val latestStatus: StateFlow<StatusPacket?> = _latestStatus.asStateFlow()

    private val _latestRssi = MutableStateFlow<Int?>(null)
    val latestRssi: StateFlow<Int?> = _latestRssi.asStateFlow()

    private val _radarState = MutableStateFlow(RssiKalmanRadar.initialState())
    val radarState: StateFlow<RadarState> = _radarState.asStateFlow()

    private val _events = MutableSharedFlow<EventPacket>(
        replay = 0,
        extraBufferCapacity = 32,
        onBufferOverflow = BufferOverflow.DROP_OLDEST,
    )
    val events: SharedFlow<EventPacket> = _events.asSharedFlow()

    private val _controlAcks = MutableSharedFlow<ByteArray>(
        replay = 0,
        extraBufferCapacity = 16,
        onBufferOverflow = BufferOverflow.DROP_OLDEST,
    )
    val controlAcks: SharedFlow<ByteArray> = _controlAcks.asSharedFlow()

    @Volatile
    private var activeServiceRef: WeakReference<SPenBleService>? = null

    internal fun attachService(service: SPenBleService) {
        activeServiceRef = WeakReference(service)
    }

    internal fun detachService(service: SPenBleService) {
        if (activeServiceRef?.get() === service) {
            activeServiceRef = null
        }
    }

    internal fun updateConnectionState(state: ConnectionState, address: String? = _connectedDeviceAddress.value) {
        _connectedDeviceAddress.value = address
        _connectionState.value = state
    }

    internal fun updateStatus(status: StatusPacket) {
        _latestStatus.value = status
    }

    internal fun updateRssi(rssiDbm: Int, radar: RadarState) {
        _latestRssi.value = rssiDbm
        _radarState.value = radar
    }

    internal fun emitEvent(packet: EventPacket) {
        _events.tryEmit(packet)
    }

    internal fun emitControlAck(payload: ByteArray) {
        _controlAcks.tryEmit(payload)
    }

    /**
     * Enqueues a serialized write to the Vendor GATT CONTROL_RX characteristic.
     * Safe to call from any thread (UI, AccessibilityService, or coroutine).
     */
    fun sendControlCommand(payload: ByteArray): Boolean {
        val service = activeServiceRef?.get() ?: return false
        return service.enqueueControlCommand(payload)
    }
}

/**
 * CompanionDeviceService binding so Android / Samsung One UI 9 Deep Sleep & Freecess
 * preserve the BLE companion link whenever the paired S-Pen Phantom is in range.
 */
class SPenCompanionDeviceService : CompanionDeviceService() {

    override fun onDeviceAppeared(associationInfo: AssociationInfo) {
        super.onDeviceAppeared(associationInfo)
        val mac = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            associationInfo.deviceMacAddress?.toString()
        } else {
            null
        }
        Log.i(TAG, "Companion device appeared (AssociationInfo): mac=$mac")
        SPenBleService.startAndConnect(applicationContext, mac)
    }

    @Deprecated("Deprecated in Android 13; kept for API 31-32 compatibility")
    override fun onDeviceAppeared(address: String) {
        @Suppress("DEPRECATION")
        super.onDeviceAppeared(address)
        Log.i(TAG, "Companion device appeared (legacy): mac=$address")
        SPenBleService.startAndConnect(applicationContext, address)
    }

    override fun onDeviceDisappeared(associationInfo: AssociationInfo) {
        super.onDeviceDisappeared(associationInfo)
        val mac = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            associationInfo.deviceMacAddress?.toString()
        } else {
            null
        }
        Log.w(TAG, "Companion device disappeared (AssociationInfo): mac=$mac")
        SPenBleService.notifyCompanionDisappeared(applicationContext, mac)
    }

    @Deprecated("Deprecated in Android 13; kept for API 31-32 compatibility")
    override fun onDeviceDisappeared(address: String) {
        @Suppress("DEPRECATION")
        super.onDeviceDisappeared(address)
        Log.w(TAG, "Companion device disappeared (legacy): mac=$address")
        SPenBleService.notifyCompanionDisappeared(applicationContext, address)
    }

    companion object {
        private const val TAG = "SPenCompanionSvc"
    }
}

/**
 * Foreground BLE service maintaining the persistent nRF54L15 S-Pen Phantom link,
 * serialized GATT descriptor/command queue, 1 Hz Kalman RSSI radar feed, and
 * high-priority separation alerts.
 */
class SPenBleService : Service() {

    private sealed interface GattOp {
        data class WriteDescriptor(
            val descriptor: BluetoothGattDescriptor,
            val value: ByteArray,
        ) : GattOp

        data class WriteCharacteristic(
            val characteristic: BluetoothGattCharacteristic,
            val payload: ByteArray,
            val writeType: Int = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT,
        ) : GattOp

        data class ReadCharacteristic(
            val characteristic: BluetoothGattCharacteristic,
        ) : GattOp
    }

    private val serviceScope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    private val gattQueueLock = Any()
    private val gattOpQueue = ArrayDeque<GattOp>()
    private var gattOpInFlight: Boolean = false
    private var gattOpTimeoutJob: Job? = null

    private val kalmanRadar = RssiKalmanRadar()

    private var bluetoothManager: BluetoothManager? = null
    private var bluetoothAdapter: BluetoothAdapter? = null
    private var bluetoothGatt: BluetoothGatt? = null

    private var controlRxChar: BluetoothGattCharacteristic? = null
    private var statusChar: BluetoothGattCharacteristic? = null

    private var rssiPollJob: Job? = null
    private var reconnectJob: Job? = null

    @Volatile
    private var targetAddress: String? = null

    @Volatile
    private var userRequestedDisconnect: Boolean = false

    @Volatile
    private var wasReadyBeforeDrop: Boolean = false

    @Volatile
    private var pendingCccdCount: Int = 0

    override fun onCreate() {
        super.onCreate()
        bluetoothManager = getSystemService(Context.BLUETOOTH_SERVICE) as? BluetoothManager
        bluetoothAdapter = bluetoothManager?.adapter
        createNotificationChannels()
        SPenConnectionBus.attachService(this)
        startForegroundCompat(buildOngoingNotification("Initializing S-Pen Phantom link..."))
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_STOP_SERVICE -> {
                userRequestedDisconnect = true
                closeGattConnection()
                SPenConnectionBus.updateConnectionState(ConnectionState.DISCONNECTED, null)
                stopForeground(STOP_FOREGROUND_REMOVE)
                stopSelf()
                return START_NOT_STICKY
            }

            ACTION_DISCONNECT -> {
                userRequestedDisconnect = true
                closeGattConnection()
                SPenConnectionBus.updateConnectionState(ConnectionState.DISCONNECTED, targetAddress)
                updateOngoingNotification("Disconnected")
                return START_STICKY
            }

            ACTION_COMPANION_DISAPPEARED -> {
                val mac = intent.getStringExtra(EXTRA_DEVICE_ADDRESS) ?: targetAddress
                if (wasReadyBeforeDrop && !userRequestedDisconnect) {
                    showSeparationAlert(mac)
                }
                return START_STICKY
            }

            ACTION_CONNECT, null -> {
                val requestedMac = intent?.getStringExtra(EXTRA_DEVICE_ADDRESS)
                    ?: loadPersistedDeviceAddress()
                if (!requestedMac.isNullOrBlank()) {
                    userRequestedDisconnect = false
                    persistDeviceAddress(requestedMac)
                    connectToDevice(requestedMac, autoConnect = true)
                } else {
                    updateOngoingNotification("Waiting for S-Pen Phantom pairing")
                }
                return START_STICKY
            }
        }
        return START_STICKY
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onDestroy() {
        rssiPollJob?.cancel()
        reconnectJob?.cancel()
        gattOpTimeoutJob?.cancel()
        closeGattConnection()
        SPenConnectionBus.detachService(this)
        SPenConnectionBus.updateConnectionState(ConnectionState.DISCONNECTED, targetAddress)
        serviceScope.cancel()
        super.onDestroy()
    }

    /* ---------------------------------------------------------------------
     * Connection Management (autoConnect = true Seamless Reconnection)
     * --------------------------------------------------------------------- */

    @SuppressLint("MissingPermission")
    private fun connectToDevice(macAddress: String, autoConnect: Boolean) {
        if (!hasBluetoothConnectPermission()) {
            Log.e(TAG, "BLUETOOTH_CONNECT permission not granted; cannot connect")
            updateOngoingNotification("Bluetooth permission required")
            return
        }

        val adapter = bluetoothAdapter
        if (adapter == null || !adapter.isEnabled) {
            Log.w(TAG, "Bluetooth adapter unavailable or disabled")
            SPenConnectionBus.updateConnectionState(ConnectionState.DISCONNECTED, macAddress)
            updateOngoingNotification("Bluetooth is off")
            return
        }

        val normalizedMac = macAddress.uppercase()
        if (bluetoothGatt != null && targetAddress == normalizedMac) {
            val state = SPenConnectionBus.connectionState.value
            if (state == ConnectionState.READY || state == ConnectionState.CONNECTED || state == ConnectionState.DISCOVERING) {
                return
            }
            // Existing GATT handle with autoConnect=true already handles seamless reconnect
            bluetoothGatt?.connect()
            SPenConnectionBus.updateConnectionState(ConnectionState.RECONNECTING, normalizedMac)
            updateOngoingNotification("Reconnecting to S-Pen Phantom...")
            return
        }

        closeGattConnection()
        targetAddress = normalizedMac

        val device: BluetoothDevice = try {
            adapter.getRemoteDevice(normalizedMac)
        } catch (e: IllegalArgumentException) {
            Log.e(TAG, "Invalid Bluetooth MAC address: $normalizedMac", e)
            return
        }

        SPenConnectionBus.updateConnectionState(ConnectionState.CONNECTING, normalizedMac)
        updateOngoingNotification("Connecting to S-Pen Phantom...")

        bluetoothGatt = device.connectGatt(
            this,
            autoConnect,
            gattCallback,
            BluetoothDevice.TRANSPORT_LE,
        )
    }

    @SuppressLint("MissingPermission")
    private fun closeGattConnection() {
        rssiPollJob?.cancel()
        rssiPollJob = null
        reconnectJob?.cancel()
        reconnectJob = null
        clearGattQueue()
        controlRxChar = null
        statusChar = null
        pendingCccdCount = 0

        val gatt = bluetoothGatt
        bluetoothGatt = null
        if (gatt != null && hasBluetoothConnectPermission()) {
            try {
                gatt.disconnect()
                gatt.close()
            } catch (e: Exception) {
                Log.w(TAG, "Exception closing BluetoothGatt", e)
            }
        }
    }

    private fun scheduleAutoReconnect(macAddress: String) {
        if (userRequestedDisconnect) return
        reconnectJob?.cancel()
        reconnectJob = serviceScope.launch {
            delay(RECONNECT_RETRY_DELAY_MS)
            if (isActive && !userRequestedDisconnect) {
                connectToDevice(macAddress, autoConnect = true)
            }
        }
    }

    /* ---------------------------------------------------------------------
     * BluetoothGattCallback (MTU 247 -> Discover -> Sequential CCCDs -> 1Hz RSSI)
     * --------------------------------------------------------------------- */

    private val gattCallback = object : BluetoothGattCallback() {

        @SuppressLint("MissingPermission")
        override fun onConnectionStateChange(gatt: BluetoothGatt, status: Int, newState: Int) {
            val mac = gatt.device?.address ?: targetAddress
            Log.i(TAG, "onConnectionStateChange: mac=$mac status=$status newState=$newState")

            if (newState == BluetoothProfile.STATE_CONNECTED && status == BluetoothGatt.GATT_SUCCESS) {
                reconnectJob?.cancel()
                cancelSeparationAlert()
                clearGattQueue()
                SPenConnectionBus.updateConnectionState(ConnectionState.CONNECTED, mac)
                updateOngoingNotification("Connected — negotiating MTU...")

                if (hasBluetoothConnectPermission()) {
                    val mtuRequested = gatt.requestMtu(REQUESTED_MTU)
                    if (!mtuRequested) {
                        Log.w(TAG, "requestMtu(247) returned false; falling back to discoverServices()")
                        SPenConnectionBus.updateConnectionState(ConnectionState.DISCOVERING, mac)
                        gatt.discoverServices()
                    }
                }
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                rssiPollJob?.cancel()
                rssiPollJob = null
                clearGattQueue()
                controlRxChar = null
                statusChar = null
                pendingCccdCount = 0

                if (wasReadyBeforeDrop && !userRequestedDisconnect) {
                    showSeparationAlert(mac)
                }
                wasReadyBeforeDrop = false

                if (!userRequestedDisconnect && !mac.isNullOrBlank()) {
                    SPenConnectionBus.updateConnectionState(ConnectionState.RECONNECTING, mac)
                    updateOngoingNotification("S-Pen disconnected — auto-reconnecting...")
                    // Keep GATT alive when status==0/8/19 for autoConnect, or reopen cleanly on stack error
                    if (status == BluetoothGatt.GATT_FAILURE || status == 133) {
                        closeGattConnection()
                        scheduleAutoReconnect(mac)
                    } else if (hasBluetoothConnectPermission()) {
                        gatt.connect()
                    }
                } else {
                    SPenConnectionBus.updateConnectionState(ConnectionState.DISCONNECTED, mac)
                    updateOngoingNotification("Disconnected")
                }
            }
        }

        @SuppressLint("MissingPermission")
        override fun onMtuChanged(gatt: BluetoothGatt, mtu: Int, status: Int) {
            Log.i(TAG, "onMtuChanged: mtu=$mtu status=$status")
            SPenConnectionBus.updateConnectionState(ConnectionState.DISCOVERING, gatt.device?.address)
            if (hasBluetoothConnectPermission()) {
                gatt.discoverServices()
            }
        }

        @SuppressLint("MissingPermission")
        override fun onServicesDiscovered(gatt: BluetoothGatt, status: Int) {
            if (status != BluetoothGatt.GATT_SUCCESS) {
                Log.e(TAG, "Service discovery failed: status=$status")
                return
            }

            val vendorService = gatt.getService(SPenPhantomGatt.SERVICE_UUID)
            if (vendorService == null) {
                Log.e(TAG, "SPenPhantomGatt.SERVICE_UUID not found on peripheral")
                updateOngoingNotification("Connected (Vendor service missing)")
                return
            }

            val eventTx = vendorService.getCharacteristic(SPenPhantomGatt.EVENT_TX_UUID)
            val statusCh = vendorService.getCharacteristic(SPenPhantomGatt.STATUS_UUID)
            val controlAck = vendorService.getCharacteristic(SPenPhantomGatt.CONTROL_ACK_UUID)
            controlRxChar = vendorService.getCharacteristic(SPenPhantomGatt.CONTROL_RX_UUID)
            statusChar = statusCh

            val notifyTargets = listOfNotNull(eventTx, statusCh, controlAck)
            pendingCccdCount = 0

            for (ch in notifyTargets) {
                if (hasBluetoothConnectPermission()) {
                    gatt.setCharacteristicNotification(ch, true)
                }
                val cccd = ch.getDescriptor(CCCD_UUID)
                if (cccd != null) {
                    pendingCccdCount++
                    enqueueGattOp(
                        GattOp.WriteDescriptor(
                            descriptor = cccd,
                            value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE,
                        )
                    )
                } else {
                    Log.w(TAG, "CCCD missing for characteristic ${ch.uuid}")
                }
            }

            // Read initial STATUS snapshot after sequential CCCD writes complete
            if (statusCh != null) {
                enqueueGattOp(GattOp.ReadCharacteristic(statusCh))
            }

            if (pendingCccdCount == 0) {
                onLinkFullyReady(gatt)
            }
        }

        override fun onDescriptorWrite(
            gatt: BluetoothGatt,
            descriptor: BluetoothGattDescriptor,
            status: Int,
        ) {
            Log.d(TAG, "onDescriptorWrite: char=${descriptor.characteristic?.uuid} status=$status")
            if (descriptor.uuid == CCCD_UUID && pendingCccdCount > 0) {
                pendingCccdCount--
                if (pendingCccdCount == 0) {
                    onLinkFullyReady(gatt)
                }
            }
            onGattOpCompleted()
        }

        override fun onCharacteristicWrite(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            status: Int,
        ) {
            Log.d(TAG, "onCharacteristicWrite: uuid=${characteristic.uuid} status=$status")
            onGattOpCompleted()
        }

        override fun onCharacteristicRead(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            value: ByteArray,
            status: Int,
        ) {
            if (status == BluetoothGatt.GATT_SUCCESS) {
                handleCharacteristicValue(characteristic.uuid, value)
            }
            onGattOpCompleted()
        }

        @Deprecated("Deprecated in API 33")
        override fun onCharacteristicRead(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            status: Int,
        ) {
            if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) {
                if (status == BluetoothGatt.GATT_SUCCESS) {
                    @Suppress("DEPRECATION")
                    val bytes = characteristic.value ?: ByteArray(0)
                    handleCharacteristicValue(characteristic.uuid, bytes)
                }
                onGattOpCompleted()
            }
        }

        override fun onCharacteristicChanged(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            value: ByteArray,
        ) {
            handleCharacteristicValue(characteristic.uuid, value)
        }

        @Deprecated("Deprecated in API 33")
        override fun onCharacteristicChanged(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
        ) {
            if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) {
                @Suppress("DEPRECATION")
                val bytes = characteristic.value ?: ByteArray(0)
                handleCharacteristicValue(characteristic.uuid, bytes)
            }
        }

        override fun onReadRemoteRssi(gatt: BluetoothGatt, rssi: Int, status: Int) {
            if (status == BluetoothGatt.GATT_SUCCESS) {
                val radar = kalmanRadar.update(rssi)
                SPenConnectionBus.updateRssi(rssi, radar)
            }
        }
    }

    private fun onLinkFullyReady(gatt: BluetoothGatt) {
        wasReadyBeforeDrop = true
        SPenConnectionBus.updateConnectionState(ConnectionState.READY, gatt.device?.address)
        updateOngoingNotification("S-Pen Phantom connected")
        startRssiPollingLoop()
    }

    /* ---------------------------------------------------------------------
     * Serialized GATT Operation Queue (Zero Overlapping GATT Operations)
     * --------------------------------------------------------------------- */

    internal fun enqueueControlCommand(payload: ByteArray): Boolean {
        val rx = controlRxChar ?: return false
        if (bluetoothGatt == null || SPenConnectionBus.connectionState.value != ConnectionState.READY) {
            return false
        }
        enqueueGattOp(
            GattOp.WriteCharacteristic(
                characteristic = rx,
                payload = payload.copyOf(),
                writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT,
            )
        )
        return true
    }

    private fun enqueueGattOp(op: GattOp) {
        synchronized(gattQueueLock) {
            gattOpQueue.addLast(op)
            if (!gattOpInFlight) {
                drainNextGattOpLocked()
            }
        }
    }

    private fun onGattOpCompleted() {
        synchronized(gattQueueLock) {
            gattOpTimeoutJob?.cancel()
            gattOpTimeoutJob = null
            gattOpInFlight = false
            drainNextGattOpLocked()
        }
    }

    private fun clearGattQueue() {
        synchronized(gattQueueLock) {
            gattOpTimeoutJob?.cancel()
            gattOpTimeoutJob = null
            gattOpQueue.clear()
            gattOpInFlight = false
        }
    }

    @SuppressLint("MissingPermission")
    private fun drainNextGattOpLocked() {
        val gatt = bluetoothGatt ?: run {
            gattOpQueue.clear()
            gattOpInFlight = false
            return
        }
        if (!hasBluetoothConnectPermission()) {
            gattOpQueue.clear()
            gattOpInFlight = false
            return
        }

        while (gattOpQueue.isNotEmpty()) {
            val op = gattOpQueue.removeFirst()
            val started = when (op) {
                is GattOp.WriteDescriptor -> executeWriteDescriptor(gatt, op)
                is GattOp.WriteCharacteristic -> executeWriteCharacteristic(gatt, op)
                is GattOp.ReadCharacteristic -> gatt.readCharacteristic(op.characteristic)
            }
            if (started) {
                gattOpInFlight = true
                gattOpTimeoutJob?.cancel()
                gattOpTimeoutJob = serviceScope.launch {
                    delay(GATT_OP_TIMEOUT_MS)
                    Log.w(TAG, "GATT operation timed out; advancing queue")
                    onGattOpCompleted()
                }
                return
            } else {
                Log.w(TAG, "Failed to initiate GATT op $op; skipping to next")
            }
        }
        gattOpInFlight = false
    }

    @SuppressLint("MissingPermission")
    private fun executeWriteDescriptor(gatt: BluetoothGatt, op: GattOp.WriteDescriptor): Boolean {
        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            gatt.writeDescriptor(op.descriptor, op.value) == BluetoothGatt.GATT_SUCCESS
        } else {
            @Suppress("DEPRECATION")
            op.descriptor.value = op.value
            @Suppress("DEPRECATION")
            gatt.writeDescriptor(op.descriptor)
        }
    }

    @SuppressLint("MissingPermission")
    private fun executeWriteCharacteristic(
        gatt: BluetoothGatt,
        op: GattOp.WriteCharacteristic,
    ): Boolean {
        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            gatt.writeCharacteristic(op.characteristic, op.payload, op.writeType) ==
                BluetoothGatt.GATT_SUCCESS
        } else {
            @Suppress("DEPRECATION")
            op.characteristic.writeType = op.writeType
            @Suppress("DEPRECATION")
            op.characteristic.value = op.payload
            @Suppress("DEPRECATION")
            gatt.writeCharacteristic(op.characteristic)
        }
    }

    /* ---------------------------------------------------------------------
     * Characteristic Payload Decoding & 1 Hz RSSI Polling
     * --------------------------------------------------------------------- */

    private fun handleCharacteristicValue(uuid: UUID, value: ByteArray) {
        when (uuid) {
            SPenPhantomGatt.EVENT_TX_UUID -> {
                val packet = decodeEventPacket(value)
                if (packet != null) {
                    SPenConnectionBus.emitEvent(packet)
                }
            }

            SPenPhantomGatt.STATUS_UUID -> {
                val status = decodeStatusPacket(value)
                if (status != null) {
                    SPenConnectionBus.updateStatus(status)
                    val chgSuffix = if (status.isCharging) " (Charging)" else ""
                    updateOngoingNotification("Connected • Battery ${status.batterySocPct}%$chgSuffix")
                }
            }

            SPenPhantomGatt.CONTROL_ACK_UUID -> {
                SPenConnectionBus.emitControlAck(value.copyOf())
            }
        }
    }

    private fun decodeEventPacket(bytes: ByteArray): EventPacket? {
        if (bytes.isEmpty()) return null
        val code = bytes[0].toInt() and 0xFF
        val confidence = if (bytes.size >= 2) (bytes[1].toInt() and 0xFF) else 100
        val tsMs = if (bytes.size >= 6) {
            ((bytes[2].toLong() and 0xFF) or
                ((bytes[3].toLong() and 0xFF) shl 8) or
                ((bytes[4].toLong() and 0xFF) shl 16) or
                ((bytes[5].toLong() and 0xFF) shl 24))
        } else {
            System.currentTimeMillis()
        }
        return EventPacket(
            gestureCode = code,
            confidence = confidence,
            timestampMs = tsMs,
            rawPayload = bytes.copyOf(),
        )
    }

    private fun decodeStatusPacket(bytes: ByteArray): StatusPacket? {
        if (bytes.size < 4) return null
        val voltageMv = (bytes[0].toInt() and 0xFF) or ((bytes[1].toInt() and 0xFF) shl 8)
        val socPct = (bytes[2].toInt() and 0xFF).coerceIn(0, 100)
        val flags = bytes[3].toInt() and 0xFF
        val beaconMask = if (bytes.size >= 5) (bytes[4].toInt() and 0xFF) else 0x01
        return StatusPacket(
            batteryMv = voltageMv,
            batterySocPct = socPct,
            isCharging = (flags and 0x01) != 0,
            buzzerEnabled = (flags and 0x02) != 0,
            imuActive120Hz = (flags and 0x04) != 0,
            beaconMask = beaconMask,
        )
    }

    @SuppressLint("MissingPermission")
    private fun startRssiPollingLoop() {
        rssiPollJob?.cancel()
        rssiPollJob = serviceScope.launch {
            while (isActive && SPenConnectionBus.connectionState.value == ConnectionState.READY) {
                val gatt = bluetoothGatt
                if (gatt != null && hasBluetoothConnectPermission()) {
                    gatt.readRemoteRssi()
                }
                delay(RSSI_POLL_INTERVAL_MS)
            }
        }
    }

    /* ---------------------------------------------------------------------
     * Notifications (Silent Ongoing Status + High-Priority Separation Alert)
     * --------------------------------------------------------------------- */

    private fun createNotificationChannels() {
        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as? NotificationManager ?: return

        val ongoingChannel = NotificationChannel(
            CHANNEL_ID_ONGOING,
            "S-Pen Phantom Connection",
            NotificationManager.IMPORTANCE_LOW,
        ).apply {
            description = "Silent ongoing status for the connected S-Pen Phantom link"
            setShowBadge(false)
            enableLights(false)
            enableVibration(false)
            setSound(null, null)
        }

        val separationChannel = NotificationChannel(
            CHANNEL_ID_SEPARATION,
            "S-Pen Separation Alerts",
            NotificationManager.IMPORTANCE_HIGH,
        ).apply {
            description = "Immediate alert when S-Pen Phantom disconnects unexpectedly"
            enableVibration(true)
            vibrationPattern = longArrayOf(0L, 250L, 120L, 250L)
        }

        nm.createNotificationChannel(ongoingChannel)
        nm.createNotificationChannel(separationChannel)
    }

    private fun startForegroundCompat(notification: Notification) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            startForeground(
                NOTIF_ID_ONGOING,
                notification,
                ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE,
            )
        } else {
            startForeground(NOTIF_ID_ONGOING, notification)
        }
    }

    private fun buildOngoingNotification(statusText: String): Notification {
        val launchIntent = packageManager.getLaunchIntentForPackage(packageName)
            ?: Intent(this, MainActivity::class.java)
        val pendingIntent = PendingIntent.getActivity(
            this,
            0,
            launchIntent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
        )

        return NotificationCompat.Builder(this, CHANNEL_ID_ONGOING)
            .setSmallIcon(android.R.drawable.stat_sys_data_bluetooth)
            .setContentTitle("S-Pen Phantom")
            .setContentText(statusText)
            .setOngoing(true)
            .setSilent(true)
            .setOnlyAlertOnce(true)
            .setPriority(NotificationCompat.PRIORITY_LOW)
            .setCategory(NotificationCompat.CATEGORY_SERVICE)
            .setContentIntent(pendingIntent)
            .build()
    }

    private fun updateOngoingNotification(statusText: String) {
        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as? NotificationManager ?: return
        nm.notify(NOTIF_ID_ONGOING, buildOngoingNotification(statusText))
    }

    private fun showSeparationAlert(macAddress: String?) {
        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as? NotificationManager ?: return
        val launchIntent = packageManager.getLaunchIntentForPackage(packageName)
            ?: Intent(this, MainActivity::class.java)
        val pendingIntent = PendingIntent.getActivity(
            this,
            1,
            launchIntent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
        )

        val detail = if (!macAddress.isNullOrBlank()) {
            "Lost connection to S-Pen Phantom ($macAddress). Tap to locate with Radar."
        } else {
            "Lost connection to S-Pen Phantom. Tap to locate with Radar."
        }

        val alert = NotificationCompat.Builder(this, CHANNEL_ID_SEPARATION)
            .setSmallIcon(android.R.drawable.stat_sys_warning)
            .setContentTitle("S-Pen Left Behind")
            .setContentText(detail)
            .setStyle(NotificationCompat.BigTextStyle().bigText(detail))
            .setPriority(NotificationCompat.PRIORITY_HIGH)
            .setCategory(NotificationCompat.CATEGORY_ALARM)
            .setAutoCancel(true)
            .setContentIntent(pendingIntent)
            .build()

        nm.notify(NOTIF_ID_SEPARATION, alert)
    }

    private fun cancelSeparationAlert() {
        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as? NotificationManager ?: return
        nm.cancel(NOTIF_ID_SEPARATION)
    }

    /* ---------------------------------------------------------------------
     * Persistence & Permission Helpers
     * --------------------------------------------------------------------- */

    private fun hasBluetoothConnectPermission(): Boolean {
        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            ContextCompat.checkSelfPermission(
                this,
                Manifest.permission.BLUETOOTH_CONNECT,
            ) == PackageManager.PERMISSION_GRANTED
        } else {
            true
        }
    }

    private fun persistDeviceAddress(address: String) {
        getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
            .edit()
            .putString(KEY_LAST_MAC, address)
            .apply()
    }

    private fun loadPersistedDeviceAddress(): String? {
        return getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
            .getString(KEY_LAST_MAC, null)
    }

    companion object {
        private const val TAG = "SPenBleService"

        private const val PREFS_NAME = "spen_phantom_ble_prefs"
        private const val KEY_LAST_MAC = "last_device_mac"

        private const val CHANNEL_ID_ONGOING = "spen_phantom_ongoing"
        private const val CHANNEL_ID_SEPARATION = "spen_phantom_separation"
        private const val NOTIF_ID_ONGOING = 4101
        private const val NOTIF_ID_SEPARATION = 4102

        private const val REQUESTED_MTU = 247
        private const val RSSI_POLL_INTERVAL_MS = 1000L
        private const val GATT_OP_TIMEOUT_MS = 5000L
        private const val RECONNECT_RETRY_DELAY_MS = 3000L

        private val CCCD_UUID: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")

        const val ACTION_CONNECT = "com.spenphantom.app.action.CONNECT"
        const val ACTION_DISCONNECT = "com.spenphantom.app.action.DISCONNECT"
        const val ACTION_STOP_SERVICE = "com.spenphantom.app.action.STOP_SERVICE"
        const val ACTION_COMPANION_DISAPPEARED = "com.spenphantom.app.action.COMPANION_DISAPPEARED"
        const val EXTRA_DEVICE_ADDRESS = "extra_device_address"

        fun startAndConnect(context: Context, deviceAddress: String?) {
            val intent = Intent(context, SPenBleService::class.java).apply {
                action = ACTION_CONNECT
                if (!deviceAddress.isNullOrBlank()) {
                    putExtra(EXTRA_DEVICE_ADDRESS, deviceAddress)
                }
            }
            ContextCompat.startForegroundService(context, intent)
        }

        fun disconnect(context: Context) {
            val intent = Intent(context, SPenBleService::class.java).apply {
                action = ACTION_DISCONNECT
            }
            context.startService(intent)
        }

        fun stop(context: Context) {
            val intent = Intent(context, SPenBleService::class.java).apply {
                action = ACTION_STOP_SERVICE
            }
            context.startService(intent)
        }

        internal fun notifyCompanionDisappeared(context: Context, deviceAddress: String?) {
            val intent = Intent(context, SPenBleService::class.java).apply {
                action = ACTION_COMPANION_DISAPPEARED
                if (!deviceAddress.isNullOrBlank()) {
                    putExtra(EXTRA_DEVICE_ADDRESS, deviceAddress)
                }
            }
            ContextCompat.startForegroundService(context, intent)
        }
    }
}
