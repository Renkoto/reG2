# reG2 for Android

An arm64 APK of the game. SDL's Android activity (`org.libsdl.app.SDLActivity`, from the SDL source that `deps.sh`
builds) runs the game, built from `port/CMakeLists.txt` as `libmain.so`, with the port's OpenGL ES renderer, sound,
setup and network code. No game data is included.

| Path | What it is |
|---|---|
| `deps.sh` | SDL 3 (shared, and its Java side), zlib, xz, unshield and libarchive for Android, from `../packaging/versions.sh` |
| `app/build.gradle.kts` | The APK: the CMake project as `libmain.so` and `libreg2import.so`, `libSDL3.so`, the Java classes |
| `app/src/main/java/org/reg2/` | The launcher, the import screen, the game's activity |
| `jni/import_jni.cpp` | The import screen's calls into `setup/` (`port_Prepare`) |
| `../src/touch_controls.cpp` | The on-screen controls, drawn by the renderer |
| `../../.github/workflows/android.yml` | The CI build: debug and release APKs as an artifact |

## Build

Needs JDK 17 or later, the Android SDK (platform 36, build-tools) with the NDK version `app/build.gradle.kts` names,
the SDK's cmake 3.31.6 and ninja.

```bash
export ANDROID_HOME=<sdk> ANDROID_NDK_HOME=<sdk>/ndk/<version>
sh port/android/deps.sh <downloads> <prefix> <build dir>     # once
cd port/android
./gradlew assembleDebug -Preg2.deps=<prefix>
adb install app/build/outputs/apk/debug/app-debug.apk
```

`reg2.deps` (the libraries' prefix) can also go in `port/android/local.properties` or `REG2_ANDROID_DEPS`;
`reg2.version` sets the version (`0.1.0-dev` by default). The debug APK's native code is built with optimisations
(`RelWithDebInfo`). A signed release APK: `assembleRelease` with `REG2_KEYSTORE`, `REG2_KEYSTORE_PASSWORD`,
`REG2_KEY_ALIAS` and `REG2_KEY_PASSWORD` set; without them it is left unsigned.

## How it runs

- **Game folder**: `Android/data/io.github.reG2_project.reG2/files/game` (app-specific storage, removed with the app),
  given to the game in `GTA2_DIR`. It holds the copied game data, `gta2_registry.ini` (the settings) and the saves.
- **Import**: the first start, or the app icon's *Import GTA2 files* shortcut, opens the import screen. The system's
  picker gives a file (the 2004 freeware `GTA2INSTALLER.exe`, a .zip, .7z or .iso) or an installed folder. Android
  gives apps streams, not paths: the pick is copied into the app's cache, `port_Prepare` (the `--prepare` step of
  `setup/setup.cpp`) checks it and copies the game's files into the game folder, then the copy is deleted. Picking
  another copy later adds the music or the movie if they were missing.
- **Lifecycle**: in the background SDL stops the game's thread and its sound; the game opens its pause menu and writes
  the settings a menu held back, in case the system ends the app there. If the OpenGL ES context was lost meanwhile,
  the renderer is made again on the new one and its textures uploaded again from copies kept for that.
  Quitting the game ends its process (`GameActivity`), so the next start loads the game afresh.
- **Input**: touch controls (`src/touch_controls.cpp`) drive a virtual SDL gamepad, as the web page's do; a gamepad,
  keyboard or mouse works as on a computer, and using one hides the touch controls while they are on AUTO. Back is
  Escape. DISPLAY's TOUCH SCREEN group sets the controls (AUTO, ON, OFF), their SIZE and OPACITY.
- **Display**: full screen in landscape, at the display's resolution and fastest refresh rate, under the camera
  cutout; the HUD keeps to a 16:9 area on wider screens. No 3D sound (no OpenAL Soft in the APK).

## Testing

```bash
adb logcat -s SDL SDL/APP DEBUG AndroidRuntime    # the game's log lines, crashes
```

An x86_64 emulator runs `-Preg2.abi=x86_64` builds (`deps.sh ... x86_64` first). Start it with
`-gpu swangle_indirect`: the emulator's default SwiftShader GLES translator rejects the renderer's lights uniform block
(it counts it against the fragment uniforms); ANGLE, browsers and phones' drivers accept it. Game data can be pushed
straight into the game folder with `adb push`, or as a .zip into `/sdcard/Download` for the import screen.
