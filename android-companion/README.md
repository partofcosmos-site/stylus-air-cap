# S-Pen Phantom Android Companion (`SPenPhantom`)

Zero-root Kotlin + Jetpack Compose companion app for **Samsung Galaxy Tab S9 FE+ (`SM-X610`, One UI 9)**.

## Features
- Persistent `connectedDevice` Foreground Service + `CompanionDeviceService` so One UI 9 Deep Sleep never drops the BLE link.
- Live 1D Kalman-filtered RSSI Proximity Radar + separation alert.
- One-tap 4 kHz Find-Me buzzer control (`CMD_RING_BUZZER` / `CMD_STOP_BUZZER`).
- Zero-root `AirActionsAccessibilityService` mapping Air Actions (`0x10..0x31`) into Samsung Notes, Camera, Media, and Presentations, plus full-volume Find-Tablet alarm (`0x30`).

## Build & Install
1. Open `android-companion/` in Android Studio Ladybug+ (JDK 17, Android SDK 35).
2. Connect Galaxy Tab S9 FE+ via USB debugging and click **Run** (`./gradlew assembleDebug`).
3. Tap **Pair / Associate S Pen**, grant Bluetooth + Notification permissions, and enable **S-Pen Phantom Air Actions** under *Settings -> Accessibility -> Installed apps*.
4. Set Battery usage for `S-Pen Phantom` to **Unrestricted** under *App info -> Battery*.
