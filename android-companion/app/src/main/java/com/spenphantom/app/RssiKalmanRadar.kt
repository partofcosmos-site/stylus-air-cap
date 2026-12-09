package com.spenphantom.app

import kotlin.math.pow

enum class ProximityBand { IMMEDIATE, NEAR, FAR, LOST }

data class RadarState(
    val rawRssiDbm: Int = -100,
    val filteredRssiDbm: Double = -100.0,
    val estimatedMeters: Double = 25.0,
    val normalizedStrength: Float = 0f,
    val band: ProximityBand = ProximityBand.LOST,
    val separationAlertActive: Boolean = false
)

class RssiKalmanRadar(
    private val processNoiseQ: Double = 0.08,
    private val measurementNoiseR: Double = 4.5,
    private val txPowerAt1m: Double = -59.0,
    private val pathLossExponentN: Double = 2.4,
    private val separationRssiThresholdDbm: Double = -88.0,
    private val separationSustainMs: Long = 10_000L
) {
    private var estimate: Double = -70.0
    private var errorCovariance: Double = 4.0
    private var initialized: Boolean = false
    private var weakSignalSinceMs: Long? = null

    fun update(rssi: Int, nowMs: Long = System.currentTimeMillis()): RadarState {
        val z = rssi.toDouble()
        if (!initialized) {
            estimate = z
            initialized = true
        } else {
            val predErr = errorCovariance + processNoiseQ
            val gain = predErr / (predErr + measurementNoiseR)
            estimate += gain * (z - estimate)
            errorCovariance = (1.0 - gain) * predErr
        }

        val meters = 10.0.pow((txPowerAt1m - estimate) / (10.0 * pathLossExponentN))
            .coerceIn(0.1, 25.0)
        val strength = ((estimate + 100.0) / 55.0).toFloat().coerceIn(0f, 1f)
        val band = when {
            meters < 0.8 -> ProximityBand.IMMEDIATE
            meters <= 3.0 -> ProximityBand.NEAR
            else -> ProximityBand.FAR
        }

        if (estimate < separationRssiThresholdDbm) {
            if (weakSignalSinceMs == null) weakSignalSinceMs = nowMs
        } else {
            weakSignalSinceMs = null
        }
        val separated = weakSignalSinceMs?.let { (nowMs - it) >= separationSustainMs } ?: false

        return RadarState(
            rawRssiDbm = rssi,
            filteredRssiDbm = estimate,
            estimatedMeters = meters,
            normalizedStrength = strength,
            band = band,
            separationAlertActive = separated
        )
    }

    companion object {
        fun initialState(): RadarState = RadarState()
    }
}
