package com.spenphantom.app

import android.accessibilityservice.AccessibilityService
import android.accessibilityservice.GestureDescription
import android.content.Context
import android.graphics.Path
import android.media.AudioAttributes
import android.media.AudioManager
import android.media.Ringtone
import android.media.RingtoneManager
import android.view.KeyEvent
import android.view.accessibility.AccessibilityEvent
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.launch

class AirActionsAccessibilityService : AccessibilityService() {

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private var activePackage: String = ""
    private var alarmRingtone: Ringtone? = null

    override fun onServiceConnected() {
        super.onServiceConnected()
        scope.launch {
            SPenConnectionBus.events.collect { evt ->
                handleOpcode(evt.opcode.toInt() and 0xFF)
            }
        }
    }

    override fun onAccessibilityEvent(event: AccessibilityEvent?) {
        if (event?.eventType == AccessibilityEvent.TYPE_WINDOW_STATE_CHANGED) {
            event.packageName?.toString()?.let { pkg -> activePackage = pkg }
        }
    }

    override fun onInterrupt() {
        stopFindTabletAlarm()
    }

    override fun onDestroy() {
        stopFindTabletAlarm()
        scope.cancel()
        super.onDestroy()
    }

    private fun handleOpcode(opcode: Int) {
        when (opcode) {
            0x30 -> startFindTabletAlarm()
            0x31 -> stopFindTabletAlarm()
            0x10 -> performSwipe(540f, 1200f, 540f, 450f)     // Flick Up
            0x11 -> performSwipe(540f, 450f, 540f, 1200f)     // Flick Down
            0x12 -> {                                         // Flick Left
                if (activePackage.contains("notes")) performGlobalAction(GLOBAL_ACTION_BACK)
                else performSwipe(900f, 700f, 200f, 700f)
            }
            0x13 -> performSwipe(200f, 700f, 900f, 700f)      // Flick Right
            0x14 -> adjustVolume(AudioManager.ADJUST_RAISE)   // Circle CW
            0x15 -> adjustVolume(AudioManager.ADJUST_LOWER)   // Circle CCW
            0x20 -> {                                         // Single Press
                if (activePackage.contains("camera")) adjustVolume(AudioManager.ADJUST_RAISE)
                else sendMediaKey(KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE)
            }
            0x21 -> sendMediaKey(KeyEvent.KEYCODE_MEDIA_NEXT) // Double Press
            0x22 -> performGlobalAction(GLOBAL_ACTION_HOME)   // Long Press
        }
    }

    private fun performSwipe(x1: Float, y1: Float, x2: Float, y2: Float) {
        val path = Path().apply { moveTo(x1, y1); lineTo(x2, y2) }
        val stroke = GestureDescription.StrokeDescription(path, 0L, 180L)
        dispatchGesture(GestureDescription.Builder().addStroke(stroke).build(), null, null)
    }

    private fun adjustVolume(direction: Int) {
        val am = getSystemService(Context.AUDIO_SERVICE) as AudioManager
        am.adjustStreamVolume(AudioManager.STREAM_MUSIC, direction, AudioManager.FLAG_SHOW_UI)
    }

    private fun sendMediaKey(keyCode: Int) {
        val am = getSystemService(Context.AUDIO_SERVICE) as AudioManager
        am.dispatchMediaKeyEvent(KeyEvent(KeyEvent.ACTION_DOWN, keyCode))
        am.dispatchMediaKeyEvent(KeyEvent(KeyEvent.ACTION_UP, keyCode))
    }

    private fun startFindTabletAlarm() {
        stopFindTabletAlarm()
        val uri = RingtoneManager.getDefaultUri(RingtoneManager.TYPE_ALARM)
            ?: RingtoneManager.getDefaultUri(RingtoneManager.TYPE_RINGTONE)
        alarmRingtone = RingtoneManager.getRingtone(applicationContext, uri)?.apply {
            audioAttributes = AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_ALARM)
                .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                .build()
            play()
        }
    }

    private fun stopFindTabletAlarm() {
        alarmRingtone?.stop()
        alarmRingtone = null
    }
}
