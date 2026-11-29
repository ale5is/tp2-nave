# Yakumo legacy Android GLES2 probe

This is a deliberately small native Android diagnostic app for the target class:

- Android 5.1 / API 22 minimum.
- 32-bit ARM `armeabi-v7a`.
- OpenGL ES 2.0.
- NativeActivity + EGL + GLESv2; no SDL, Vulkan, Java UI, game assets, or Yakumo runtime.

It creates an EGL ES2 context, clears the display to a dark blue color, and writes the actual GL/EGL renderer, vendor, GLSL version, surface dimensions, maximum texture size, and extension list to Android logcat. It also runs small runtime checks for vertex/fragment shader compile+link, an RGBA texture-backed framebuffer with a 16-bit depth renderbuffer, and a 3x5 non-power-of-two texture upload.

## Build

The pinned CI toolchain is JDK 11, Gradle 6.7.1, Android Gradle Plugin 4.2.2, Android NDK 21.4.7075529, CMake 3.18.1, and Android platform/build tools 30 / 30.0.3.

From this directory, with those tools installed:

```sh
gradle --version
gradle :app:assembleDebug
```

APK output:

```
app/build/outputs/apk/debug/app-debug.apk
```

Install on an API 22+ ARMv7 device:

```sh
adb install -r app/build/outputs/apk/debug/app-debug.apk
adb logcat -s YakumoGLES2Probe
```

The expected visible result is a landscape screen filled with dark blue. The log must report non-null `GL_VERSION`, `GL_RENDERER`, `GL_VENDOR`, and `GL_SHADING_LANGUAGE_VERSION`, followed by `TEST shader_compile_link=PASS`, `TEST rgba8_fbo_depth16=PASS`, and `TEST npot_clamp_texture=PASS`. A failure line includes the GL status/error code and should be saved with the device's complete logcat.

## What a pass proves

A successful install, launch, EGL initialization, GLES2 clear, and log output proves only that this minimal native app can use the device's Android/ARMv7/EGL/GLES2 stack. It does not prove that Yakumo, SDL3, the PSP GPU emulation, audio, video, or the game can run.

## Failure reporting

Capture:

```sh
adb logcat -c
adb shell am force-stop org.yakumo.legacy.gles2probe
adb shell monkey -p org.yakumo.legacy.gles2probe 1
adb logcat -d -s YakumoGLES2Probe:E AndroidRuntime:E linker:E
```

If Android rejects the APK, record the complete `adb install` error. If the app opens and closes, capture the logcat output above.
