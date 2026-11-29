# GLES2 renderer port — implementation checkpoint

Pinned upstream: TeamGDB/Yakumo `b63d652d1fa79dcc8a3e392f2cbb27e3d985f7f4`.

Target: Philips QM152E class device, Android 5.1 / API 22, ARMv7, Mali-450 MP, OpenGL ES 2.0.

## Important source-level discovery

The PSP GE parser is already independent of Vulkan. `host/gpu/ge_state.hpp` defines `DrawCall`, decoded `Vertex` data, textures, render targets, blend/depth/alpha state, viewport, fog and lighting. `GeState` emits those calls through a sink. This means a GLES2 backend does not need to reimplement the PSP display-list parser.

The backend boundary is currently hidden inside `VulkanRenderer::submit(const DrawCall&, const GuestMemory&)`. The existing Vulkan implementation then performs GPU vertex decode, batching, texture caching, framebuffer targets, frame presentation, readback and UI composition. The GLES2 backend should consume the already-decoded `DrawCall::vertices` first and leave `DrawCall::raw_vertices` unused.

## First shader checkpoint

The files in `gles2-shaders/` are an initial GLSL ES 1.00 shader pair for a deliberately limited first renderer milestone:

- object-space position transformed by a host-provided matrix;
- through-mode screen coordinates;
- vertex color and UV interpolation;
- decoded guest texture sampling;
- PSP texture functions: modulate, decal, blend and replace;
- optional UV rectangle clamp for through-mode tiles;
- linear fog;
- PSP alpha-test comparisons.

They intentionally do not yet implement PSP per-vertex lighting, separate specular, sharp-bilinear filtering, GPU raw-vertex decoding, frame interpolation, or the complete render-state mapping. They are source assets, not yet wired into the upstream CMake build and not yet validated by a GLES compiler or the television.

## Backend extraction plan

1. Keep `GeState`, `DrawCall`, CPU texture decoding and HLE/kernel untouched.
2. Extract the non-graphics window/input/touch/frame-control surface from `VulkanRenderer` into a backend-neutral renderer contract. Keep the existing class/API available to desktop builds while this happens.
3. Add `Gles2Renderer` for Android legacy builds. Initially it uses SDL's GLES context and GLES2 calls, with CPU-decoded vertices and textures.
4. Add a 480x272 RGBA offscreen framebuffer (FBO) and depth buffer. Render the PSP display into that target, then scale it to the Android window.
5. Implement state translation in a fixed order: viewport/scissor, culling, depth test/write, blend factors/equation, texture filtering/wrapping, alpha test, color mask/clear mode.
6. Add lighting as a second shader milestone. The upstream Vulkan vertex shader evaluates up to four PSP lights, material update masks, specular and reverse normals; this logic must be ported deliberately, not silently omitted.
7. Port readback/writeback for guest VRAM copies and movie frame uploads before claiming game compatibility.
8. Replace Dear ImGui's Vulkan renderer backend with its OpenGL ES 2-compatible path, or temporarily disable the overlay UI while the game renderer is proven. SDL input and touch controls should remain.
9. Disable Vulkan-only features for this build: raw vertex SSBO decode, specialization-constant pipelines, interpolation scratch buffers, GPU timestamps and Vulkan descriptor pools.

## Memory policy for a 1 GiB device

- Start at native 480x272; do not allocate the Vulkan renderer's 32 MiB-per-frame vertex regions or 3-frame interpolation buffers.
- Use a bounded CPU vertex staging buffer sized from measured draw volume, with a hard overflow diagnostic.
- Keep the guest texture cache bounded and evict least-recently-used entries.
- Use one or two framebuffer targets, not one high-resolution target per observed VRAM address.
- Turn off HD replacement textures, MMPX, sharp-bilinear and frame interpolation in the first target build.
- Keep movie decode buffers bounded and measure peak RSS before enabling higher resolutions.

## Not yet done

- No upstream renderer source has been changed.
- No GLES2 renderer class is integrated.
- These shaders have not been compiled or run on the target GPU.
- The Android app still needs the Vulkan dependency removed and a GLES2 UI path selected.
- No working Yakumo APK is claimed.


## Backend code checkpoint (2026-11-28)

A standalone first-pass implementation now lives in `gles2-backend/`:

- `Gles2Renderer` consumes the existing `mhp3rd::gpu::DrawCall` type.
- It compiles/links GLES2 shaders at runtime and retains the driver's shader log on failure.
- It streams CPU-decoded vertices and 16-bit indices through bounded-per-draw GL buffer uploads.
- It handles object-space MVP transforms, PSP through-mode coordinate conversion, vertex colour, primitive selection, depth test/write and face culling.
- It rejects raw-vertex decode rather than rendering invalid geometry.
- It expands PSP sprite vertex pairs into two triangles, preserving the GE's second-vertex depth/color/normal rule.
- A CPU decoder converts PSP 5650/5551/4444/8888 and CLUT4/8/16/32 textures, including block-aligned swizzled payloads, into RGBA8888. The renderer now has a GuestMemory submission overload that snapshots texture and CLUT bytes, uploads changed images to a GLES2 texture, caches the last uploaded texture, applies UV transforms and PSP texture functions (modulate/decal/blend/replace/add), and samples it in the draw shader.
- DXT1/3/5 remain explicitly unsupported by this GLES2 decoder.
- Its CMake target links only GLESv2 and includes the pinned upstream GPU/PSP headers.

The Android CI now has a separate NDK cross-compile step for this backend targeting `armeabi-v7a` / API 22, in addition to the diagnostic APK. The diagnostic APK is still not the Yakumo game port.

### Remaining integration work

This backend is not yet called by Yakumo's game loop. The Vulkan renderer still owns SDL window/event handling, frame pacing, render targets, readback, audio/video presentation and ImGui. Next integration work is to extract a backend-neutral renderer surface, create the SDL GLES context on Android, route GE draw sinks to `Gles2Renderer`, and then connect the standalone texture decoder to guest-memory snapshots and GLES texture upload, add PSP blend/alpha/fog/lighting, framebuffer transfers and UI. No game-ready APK or physical TV test is claimed.

### GLES2 framebuffer write-back checkpoint

The standalone backend now exposes has_framebuffer_for_address() and
read_back_framebuffer(). The latter reads the matching offscreen FBO with
glReadPixels, restores the previous framebuffer binding and pack alignment,
flips the OpenGL bottom-up rows, resamples the GLES surface to the PSP's
480x272 logical framebuffer, and packs the target's PSP 5650/5551/4444/8888
format. It writes only the visible 480 pixels of each guest row, preserving
stride padding, and refreshes the target's guest-memory comparison snapshot.

The GE block-transfer sink now invokes that readback before copying whenever
the source lies inside a known GLES2 render target. A failed readback fails
the transfer explicitly rather than using stale guest RAM. The alias snapshot
sampling interval was tightened from 256 to 64 bytes; this reduces but does
not eliminate the chance of missing CPU writes between sampled words.

This path is compiled for ARMv7/API 22 in CI, but has not yet been exercised
against a live EGL context or on the Philips MT5861. Its nearest-neighbour
resampling and GL readback orientation still require runtime image comparison.

### Explicit PSP display-buffer selection

The renderer now provides select_display_framebuffer(address, stride, format)
and clear_display_framebuffer(). When a display buffer is selected, end_frame
presents only the matching render target, resolving canonical guest-address
aliases and requiring the selected stride and pixel format to match the target.
It deliberately does not fall back to a different recently drawn target when
the selected display buffer has not been rendered or does not match.

The pinned Yakumo revision does not expose an sceDisplaySetFrameBuf callback
through the standalone GE draw sink. The HLE/platform layer must call this API
with the PSP address, buffer width/stride and pixel format; until that
connection is made, the legacy last-drawn-target fallback remains active.
This is an explicit integration boundary, not a claim that PSP display
selection is fully wired.
