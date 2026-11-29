# Technical audit: Android Legacy feasibility

Audit date: 2026-11-28

## Upstream snapshot

- Project: https://github.com/TeamGDB/Yakumo
- Pinned upstream commit: `b63d652d1fa79dcc8a3e392f2cbb27e3d985f7f4`
- Upstream source is linked as the Git submodule at `upstream/`.
- Yakumo is a native C++ static recompilation project for Monster Hunter Portable 3rd HD Ver. It is not an emulator frontend. The user's own game image is required; game-derived generated code and game assets must not be committed.

## Target device

- Philips QM152E / MT5861
- Android 5.1, API 22
- ARMv7 32-bit
- Mali-450 MP, OpenGL ES 2.0
- Approximately 1 GiB RAM

These target properties come from the device diagnostics previously supplied by the project owner. Actual Vulkan support has not been demonstrated; the reported graphics API is OpenGL ES 2.0.

## Verified blockers in the pinned upstream source

1. **Wrong Android ABI.** The upstream Android APK script explicitly packages `arm64-v8a`; the target is 32-bit ARMv7 (`armeabi-v7a`).
2. **Android version floor.** `profiles/mhp3rd/packaging/android/build_apk.sh` sets `min_sdk=29` and documents Android 10 / API 29 as required. The target is API 22.
3. **Vulkan is mandatory.** `AndroidManifest.xml` declares Vulkan 1.1 as a required feature (`0x401000`). The target reports GLES 2.0 / Mali-450, not Vulkan 1.1.
4. **Renderer is Vulkan-specific.** The profile CMake configures the renderer only when SDL3, Vulkan and `glslangValidator` are found, then compiles `vulkan_renderer.cpp` and Dear ImGui's SDL3/Vulkan backend. There is no GLES2 renderer selected by this build.
5. **Current source baseline is modern.** The root CMake project requires C++20 and CMake 3.20+. API 22 compatibility must be evaluated across the full NDK/SDL3/FFmpeg/dependency chain; lowering the manifest's minimum SDK alone is not a port.

## What this means

The upstream Android APK is not installable/runnable on the QM152E as-is. Renaming the APK, changing only the manifest, or changing only the ABI setting would not solve the missing 32-bit build and Vulkan renderer.

A viable legacy port needs at least:
- a 32-bit ARMv7 Android build and compatible native dependency set;
- a verified Android API 22-compatible NDK / C++ runtime / SDL Android layer;
- an OpenGL ES 2.0 renderer (GLSL ES 1.00), including the PSP GE operations used by Yakumo;
- Android packaging, storage, input and audio adaptations;
- memory/performance reductions for a 1 GiB device.

## Implementation sequence

### Phase A — establish a reproducible legacy toolchain
- Pin NDK, CMake, SDL and FFmpeg versions that can actually target API 22 and armeabi-v7a.
- Compile a tiny SDL Android application for API 22 / armeabi-v7a first.
- Verify that the app launches on the TV before bringing in the game engine.

### Phase B — split renderer interfaces from Vulkan
- Identify every Vulkan type and operation crossing the renderer boundary.
- Define backend-neutral GE rendering/resource interfaces.
- Keep the existing Vulkan backend intact for supported devices.
- Add GLES2 shader translation and state/resource handling.

### Phase C — port and reduce the runtime
- Build the PSPRecomp core for ARMv7 and resolve alignment, atomics, threading and ABI issues.
- Audit generated AOT code and all 355 overlay modules for ARMv7 shared-library loading.
- Reduce texture caches, render targets, decoded media buffers and overlay residency.

### Phase D — device validation
- Install and launch a minimal app.
- Confirm GLES2 context creation and shader compilation.
- Confirm Yakumo bootstrap, installer and title screen.
- Progress through village, a mission, sound, save and reload.
- Collect logcat and Yakumo logs for every failure.

## Current status

This commit establishes the upstream source pin and records verified incompatibilities. It does **not** yet contain a GLES2 implementation, an ARMv7 build, or a working APK. Do not label an APK as compatible until it has been installed and tested on the Philips QM152E.

## Android packaging constraints discovered in the pinned upstream revision

The pinned Yakumo Android package is not a usable starting APK for this TV:
its manifest requires Vulkan 1.1, `build_apk.sh` hardcodes
`arm64-v8a` and `min_sdk=29`, and `release_android.sh` checks for
`arm64-v8a` / Android 10. These are packaging and native-build constraints,
not a limitation of SDL3 itself: SDL3's Android documentation lists API 21
(Android 5.0) as its minimum supported API. The TV's API 22 is therefore
within SDL3's stated platform floor, but the complete Yakumo binary still
needs an ARMv7/API22 build and a GLES2-only renderer configuration. Removing
the manifest Vulkan requirement alone would not make the current Vulkan
runtime work.

References:
- SDL3 Android minimum API: https://github.com/libsdl-org/SDL/blob/main/docs/README-android.md
- Pinned upstream packaging files: `profiles/mhp3rd/packaging/android/AndroidManifest.xml`,
  `build_apk.sh`, and `scripts/release_android.sh`.
