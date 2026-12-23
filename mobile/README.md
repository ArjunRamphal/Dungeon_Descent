# Dungeon Descent Mobile (Capacitor)

Android (and iOS-ready) mobile app wrapping the full-parity Dungeon Descent Web Edition (`../web`) and offline runtime assets (`../assets`).

## Prerequisites
- **Node.js 22+**
- **Java 21 (JDK 21)** (`JAVA_HOME` pointing to JDK 21)
- **Android SDK** (`ANDROID_HOME` set, with API 34/35 platform and build-tools)

## Common Commands (run inside `mobile/`)

```powershell
# Install Capacitor dependencies
npm install

# Stage web/ + runtime assets into mobile/www/ and sync into Android
npm run sync

# Regenerate Android launcher icons & splash screens from assets/images/
npm run icons

# Build a debug APK (mobile/android/app/build/outputs/apk/debug/app-debug.apk)
npm run build:debug

# Build an unsigned release APK
npm run build:release

# Open the Android project in Android Studio
npm run open:android
```

## Install on a Connected Android Device or Emulator

```powershell
adb install -r mobile\android\app\build\outputs\apk\debug\app-debug.apk
```

## Notes
- **Offline Assets:** `scripts/sync_web.mjs` copies `web/` and `assets/` into `mobile/www/`, excluding unused desktop-only SFML animation frames (`startscreen2..80.jpg`, `candle2..11.jpg`) while keeping poster frames (`startscreen1.jpg`, `candle1.jpg`).
- **Online Sync:** Player Accounts, Cloud Codex sync, and Global Leaderboards connect to `https://dungeondescent.duckdns.org/api/*` using Bearer token authentication from the `https://localhost` Capacitor WebView origin.
- **Native Integrations:** Hardware back button navigation, dark status/navigation bars, native splash screen, background audio pause/resume, and haptic feedback are wired automatically in `web/js/app.js` and `web/js/audio.js` when running inside Capacitor.
