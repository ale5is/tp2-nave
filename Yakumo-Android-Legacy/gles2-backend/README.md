# GLES2 backend prototype

This directory contains a separate GLES2 backend against Yakumo's existing
`mhp3rd::gpu::DrawCall` and `GeState` interfaces.

## Implemented

- GLES2 shader compile/link with driver logs on failure.
- Streaming vertex and index buffers; raw GPU-decode draws are rejected explicitly.
- PSP sprite pairs expanded to two triangles with GE flat-attribute semantics.
- PSP-native DXT1/3/5 block decoding, including index-first color blocks, DXT1 transparent mode, DXT3 explicit alpha and DXT5 interpolated alpha. DXT5's PSP alpha byte ordering follows the independent psprecomp reference implementation and still needs comparison with an MHP3rd-captured texture. DXT follows the PSP's independent 4x4 block-row layout; the GE swizzle flag does not reorder its blocks.
- CPU texture decoding for RGBA5650/5551/4444/8888 and CLUT4/8/16/32.
- Block-aligned PSP swizzle deswizzling and bounds-checked guest-memory snapshots.
- GLES2 texture upload with a last-texture upload cache, UV scale/offset and texture functions (modulate, decal, blend, replace, add).
- Alpha test with PSP comparison functions and reference mask.
- Per-vertex fog path in the GLES2 shader: transforms object-space positions by `view * world`, interpolates signed view-space Z and applies Yakumo's `(viewZ + fogEnd) * fogScale` equation and packed fog color after texturing. The equation is matched to the pinned Vulkan shader; image-level equivalence is not yet measured. The window presentation pass explicitly disables fog so stale GE uniforms cannot tint the displayed image.
- Four-light fixed-function GE lighting in the vertex shader: global ambient, material update mask, emissive/diffuse/specular terms, directional/point/spot lights, attenuation, spot cone, reverse normals and separate specular after texturing. The equations and packed register mapping were ported from the pinned Yakumo shader; image-level equivalence and Mali-450 performance are not yet measured.
- PSP viewport/scissor mapping, depth range, depth compare/write, culling and blend factors/equations. Optional MIN/MAX equations are now gated by an exact `GL_EXT_blend_minmax` extension-token check; unsupported devices fail the affected draw explicitly instead of issuing an invalid GL enum.
- GE clear-mode draws with independent RGB/alpha write masks, blend/texture bypass and optional depth-buffer writes. Yakumo defines clear flag bits 8..10 as color, alpha/stencil and depth; the draw-call representation normalizes them to bits 0..2.
- `Gles2RenderBridge` installs draw and GE block-transfer sinks. Block transfers
  validate all source and destination rows before writing, snapshot the full
  source rectangle to preserve overlapping copies, reject invalid ranges and
  transfers over 16 MiB, and expose failures through `last_transfer_error()`.
  Draw submission failures are retained in `last_render_error()`; `healthy()`
  reports either class of failure. `execute_display_list()` provides one
  checked GE execution scope: it attaches the bridge with RAII, executes the
  list, detaches even on exceptions, and returns the backend health result.
  Detach the bridge before either referenced object is destroyed.
- PSP through-mode coordinate conversion for a 480x272 target, frame clear/flush and resize.
- `select_display_framebuffer(address, stride, format)` selects the exact PSP display target for presentation and resolves canonical guest-address aliases. `end_frame(memory)` can also present CPU-produced main-RAM display buffers: it decodes PSP 5650/5551/4444/8888 rows using the guest stride, validates the mapped extent, uploads a dedicated GLES2 texture and presents it. A missing EDRAM FBO is an explicit error rather than a stale-memory fallback. `clear_display_framebuffer()` restores the bootstrap last-drawn-target fallback. The pinned Yakumo draw-sink interface does not itself expose `sceDisplaySetFrameBuf`, so the HLE/platform layer still needs to call this API.
- Main-RAM presentation uses persistent CPU staging buffers and a persistent GLES2 texture (`glTexImage2D` once, then `glTexSubImage2D` per frame) to avoid per-frame heap churn and texture-storage reallocation on low-memory legacy devices. `end_frame(memory)` now returns whether a frame was actually presented and reports failures through `last_error()`.
- Per-address GLES2 offscreen color/depth targets. Exact-base framebuffer texture aliases are copied with `glCopyTexImage2D` into a separate sampling texture, never sampled from the currently attached color texture; the copy is refreshed after subsequent draws via a target draw serial.
- Pending framebuffer-alias texture selection is consumed at the start of each draw submission, so an early validation failure cannot leak a previous draw's transient texture into a later submission.
- The framebuffer sampling copy has an explicit validity bit: a newly allocated copy is populated even when its target draw serial is still zero, avoiding a first-use sample from undefined texture storage.
- Framebuffer texture alias lookup now accepts interior guest addresses only for direct, unswizzled 16/32-bit views with matching pixel size and row stride, validates the pixel-aligned subregion against the 480x272 target, and offsets the UV transform to that subregion. A guest-memory snapshot (one word per 64 bytes, captured before the first target draw) rejects the GPU copy if the guest has since modified any sampled region. This remains sampled detection, not a write-generation guarantee; writes between sample points can be missed. Targets first created without a GuestMemory-backed submit do not gain alias eligibility.

## Remaining work

This is a backend seam and prototype, not a complete Android Yakumo port. It is
not yet installed into the upstream Android application/runtime. Framebuffer
support is still partial: the backend owns per-address offscreen targets,
tracks stride/format and draw serial, creates separate sampling copies for
framebuffer texture aliases, has readback for GE block transfers, and now has
an explicit CPU/main-RAM display upload path. The full HLE display-flip
lifecycle is not integrated, and guest-memory alias detection remains sampled
rather than a write-generation guarantee.

The framebuffer path now has an initial GE-transfer write-back path and an explicit display-buffer selection API. The remaining integration step is wiring the PSP sceDisplaySetFrameBuf HLE call into that API and validating the complete presentation lifecycle. Other outstanding work includes exact separate fixed-colour blend behavior, UI/ImGui, SDL event/input lifecycle, full raw-vertex GPU decode/skinning. Lighting and fog now have initial GLES2 shader implementations, but still need image-by-image comparison against Vulkan on representative scenes and profiling on the Mali-450. 

The caller must create and make a GLES2 EGL context current before
`initialize()`, and call `shutdown()` while that context is current. The
target is Android API 22 / ARMv7. CI compilation and physical Philips TV runtime
validation are separate acceptance steps.

## Android API 22 diagnostic APK

The separate `android-gles2-probe` app now builds successfully in CI for
`armeabi-v7a` / API 22. It creates an EGL ES2 context and tests shader
compile/link, RGBA8 + depth16 FBO rendering/readback, and a 3x5 NPOT texture.
The successful build is a diagnostic probe only: it contains no Yakumo runtime,
SDL, Vulkan replacement, game code or assets. Its expected blue screen is an
intentional clear color; the meaningful results are the `YakumoGLES2Probe`
logcat lines. The APK has not yet been run on the Philips MT5861.

## First HLE wiring patch (pinned upstream)

A source patch is maintained at
`../patches/0001-hle-gles2-display.patch`. It targets the pinned
`profiles/mhp3rd/host/hle/hle_media.cpp` revision and performs the first
runtime handoff:

- Adds a `Gles2RenderBridge` owner to `MediaState`.
- Uses the GE CPU vertex path (raw GPU vertex decode/skinning replay disabled).
- Installs the GLES2 draw and checked block-transfer sinks while a display
  list executes, then detaches them safely.
- Starts a frame at the first GE list and presents the selected PSP framebuffer
  from `sceDisplaySetFrameBuf`, including the main-RAM upload path.
- Makes the GLES2 and Vulkan renderer compile-time choices mutually exclusive.

The patch's context was checked against the exact pinned upstream source.
It is an integration patch, not proof that the complete Android app builds:
the platform must create an EGL ES2 context before `register_media()`, link
the GLES2 backend into the host target, and define
`MHP3RD_HAS_GLES2_RENDERER` without defining `MHP3RD_HAS_RENDERER`.

This first HLE path intentionally omits Vulkan-only UI, photo/free-camera,
frame interpolation, GPU raw-vertex decode and Vulkan presentation hooks.
The Android SDL/EGL lifecycle, input mapping, audio sink and final APK target
still need integration. It is not yet a playable game build.
