# reG2 for Android

One APK of the game for arm64 and 32-bit ARM (`arm64-v8a` and `armeabi-v7a`). SDL's Android activity
(`org.libsdl.app.SDLActivity`, from the SDL source that `deps.sh` builds) runs the game, built from `port/CMakeLists.txt` as `libmain.so`, with the port's OpenGL ES renderer, sound,
setup and network code. No game data is included.

| Path | What it is |
|---|---|
| `deps.sh` | SDL 3 (shared, and its Java side), zlib, xz, unshield and libarchive for Android, from `../packaging/versions.sh` |
| `app/build.gradle.kts` | The APK: the CMake project as `libmain.so` and `libreg2start.so`, `libSDL3.so`, SDL's Java classes |
| `app/src/main/java/org/reg2/GameActivity.java` | SDL's activity for the game |
| `jni/start.cpp` | `libreg2start.so`, SDL's main library: the setup (`setup/`), then the game's `libmain.so` |
| `../src/touch_controls.cpp` | The on-screen controls, drawn by the renderer |
| `../../.github/workflows/android.yml` | The CI build: debug and release APKs as an artifact, and a release's signed APK |
| `../../fastlane/metadata/android/` | The store texts and images that F-Droid and other clients read |

## Build

Needs JDK 17 or later, the Android SDK (platform 36, build-tools) with the NDK version `app/build.gradle.kts` names,
the SDK's cmake 3.31.6 and ninja.

```bash
export ANDROID_HOME=<sdk> ANDROID_NDK_HOME=<sdk>/ndk/<version>
sh port/android/deps.sh <downloads> <prefix> <build dir>     # once: <prefix>/arm64-v8a and <prefix>/armeabi-v7a
cd port/android
./gradlew assembleDebug -Preg2.deps=<prefix>
adb install app/build/outputs/apk/debug/app-debug.apk
```

`reg2.deps` (deps.sh's prefix) can also go in `port/android/local.properties` or `REG2_ANDROID_DEPS`;
`reg2.version` sets the version (`0.1.0-dev` by default): `versionName` is that version and `versionCode`
x × 10000 + y × 100 + z for x.y.z, so y and z stay below 100. The debug APK's native code is built with optimisations
(`RelWithDebInfo`). A signed release APK: `assembleRelease` with `REG2_KEYSTORE`, `REG2_KEYSTORE_PASSWORD`,
`REG2_KEY_ALIAS` and `REG2_KEY_PASSWORD` set; without them it is left unsigned.

The release APK is meant to be reproducible: the same commit, tools and libraries give the same unsigned contents in any
folder (the compilers map the checkout's and the libraries' paths away, and the APK has no dependency metadata block),
so a store such as F-Droid can rebuild it and publish it with our signature.

## Releases

A release (`release.yml`, run by hand with a version x.y.z) tags the commit and runs `port.yml` on the tag, which
calls `android.yml` to build the release APK of that version, signed, as `reG2-android-universal.apk` in the draft
release. Without the signing secrets that job fails, and so does the release. The name has no version, so
`https://github.com/reG2-project/reG2/releases/latest/download/reG2-android-universal.apk` stays valid.

Before a release, add `fastlane/metadata/android/en-US/changelogs/<versionCode>.txt` (for 0.9.0, `900.txt`): a few
lines that F-Droid and Obtainium show as the release's changes.

### Signing key (once)

The key signs every release: keep the keystore and its passwords safe and backed up. An app signed with another key
cannot update it.

1. Make the keystore (a PKCS12 file; `keytool` comes with the JDK), and answer its questions:
   ```bash
   keytool -genkeypair -v -keystore reg2-release.p12 -storetype PKCS12 -alias reg2 -keyalg RSA -keysize 4096 \
       -validity 10000
   ```
2. In the repository's *Settings > Secrets and variables > Actions*, add four repository secrets:
   - `ANDROID_KEYSTORE_BASE64`: the keystore in base64, the output of `base64 -w0 reg2-release.p12`
   - `ANDROID_KEYSTORE_PASSWORD`: the keystore's password
   - `ANDROID_KEY_ALIAS`: `reg2`
   - `ANDROID_KEY_PASSWORD`: the key's password (the keystore's, for a PKCS12 file)
3. The certificate's fingerprint, for Obtainium or a store that checks it:
   ```bash
   keytool -list -v -keystore reg2-release.p12 -alias reg2 | grep SHA256
   ```

## How it runs

- **Game folder**: `Android/data/io.github.reG2_project.reG2/files/game` (app-specific storage, removed with the app),
  the setup's per-user folder there. It holds the copied game data, `gta2_registry.ini` (the settings) and the saves.
- **Setup**: the first start, or the app icon's *Import GTA2 files* shortcut (`--setup`), runs the setup of
  `setup/setup.cpp` as on a computer, with SDL's message boxes and file dialog: a file (the free installer
  `GTA2INSTALLER.exe`, a .zip or the CD's .iso), no folder, which SDL's Android dialog doesn't pick. Android gives apps a
  `content://` URI, not a path: the file is copied into the app's cache, read from there and deleted. The setup runs in
  `libreg2start.so`, before the game's library loads: in the game's global constructors, where it runs elsewhere, the
  system's loader is locked and the dialogs' threads wait for it.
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

The game's stdout and stderr go to logcat too, under `reG2`. A debug APK takes the game's diagnostic variables as
`env.` extras, for example frame statistics every 120 frames and a present log with GPU times:

```bash
adb shell am start -n io.github.reG2_project.reG2/org.reg2.GameActivity --es env.GTA2GL_STATS 120 \
    --es env.GTA2_PRESENT_LOG /sdcard/Android/data/io.github.reG2_project.reG2/files/present.log
```

`-Preg2.abis` picks the ABIs (comma separated, deps.sh's libraries built for each): an x86_64 emulator runs
`-Preg2.abis=x86_64` builds (`deps.sh <downloads> <prefix> <build dir> x86_64` first), a 32-bit x86 one `x86`. Its
default GLES translator takes 76 dynamic lights of the renderer's 256 (the renderer fits the count to the driver); `-gpu swangle_indirect` (ANGLE)
takes them all. Game data can be pushed straight into the game folder with `adb push`, or as a .zip into
`/sdcard/Download` for the setup.
