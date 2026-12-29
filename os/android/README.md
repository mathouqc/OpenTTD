# Android build (mobile-ui fork)

OpenTTD 16.0 built for Android with SDL2, as in Phase 1 of `../../fork/PLAN.md`.

## Build

Requirements: the Windows build in `../../build` (it provides the string and
settings generators), Android SDK with an NDK (`%LOCALAPPDATA%\Android\Sdk`),
vcpkg (`VCPKG_ROOT`), JDK 17 (Scoop `openjdk17`), and OpenGFX in
`build\baseset` or downloaded by the game into `Documents\OpenTTD`.

```powershell
.\build-android.ps1                           # x86_64, for the emulator
.\build-android.ps1 -Abi arm64-v8a -Install   # phone over USB (USB debugging on)
.\build-android.ps1 -SkipNative               # only repackage (Java, assets)
```

The first build per ABI takes about 10 minutes (vcpkg libraries and the game);
later builds only recompile what changed.

## How it fits together

- `src/os/android/android_main.cpp`: `SDL_main`, called by SDL's Java activity.
  Sends stdout/stderr to logcat, locks landscape, sets the folders, then runs
  the normal OpenTTD main.
- `CMakeLists.txt`: on Android the game is the shared library `libmain.so`.
- `app/.../OpenTTDActivity.java`: unpacks the game data from the APK on the
  first start after an install or update, writes `default-openttd.cfg` if
  there is no config yet, passes test arguments.
- `app/.../org/libsdl/app/`: SDL 2.32.10's Java glue, unchanged. It must match
  the SDL2 version vcpkg builds; update both together.
- `vcpkg/`: the Android library list and triplets (SDL2 shared, the rest static).

## On the device

Minimum Android 11 (API 30): from 11 on, other apps cannot read
`Android/data`, which holds `secrets.cfg` and `private.cfg`. Android backup is
off for the same reason. Launch arguments (`-e args`) only work in APKs built with `-LaunchArgs`.

Everything is in `/sdcard/Android/data/io.github.mathouqc.openttdmobile/files`:
`game/` (unpacked data), `.config/openttd/openttd.cfg`, and saves and
screenshots under `.local/share/openttd/`.

```sh
adb logcat -s OpenTTD SDL SDL/APP                       # game output
adb shell am start -S -n io.github.mathouqc.openttdmobile/.OpenTTDActivity -e args "'-g -G 12345'"
adb pull /sdcard/Android/data/io.github.mathouqc.openttdmobile/files/.local/share/openttd/save
```

## Phase 1 results (emulator, Android 17, 2400x1080)

Works: start in landscape fullscreen, menus by tap, map scrolling with one
finger, new game, saving, sound (OpenSFX). Game data unpacks in under a second;
the app opens in about 1.6 s.

Touch problems seen, for later phases:
- OpenTTD draws its own mouse pointer.
- Tapping shows hover tooltips, which can cover menu items.
- The Android keyboard opens with the Save window and hides its buttons.
- No pinch zoom and no right-click (needed for some actions).
- Toolbar buttons are about 3 mm wide on a phone: too small for fingers.
- Not included yet: music (Android has no MIDI player for OpenMSX), FreeType
  fonts (sprite fonts only), content downloads (no libcurl).

## Phase 1 results (real phone, arm64)

Surprisingly playable. Text is small but readable at the default scale.
Fast-forward stays smooth. Not easy enough to use for a 30-minute battery
test yet. A physical controller does nothing (16.0 has no gamepad support).
