# GLES2 backend prototype

This directory contains a separate GLES2 backend against Yakumo's existing
`mhp3rd::gpu::DrawCall` and `GeState` interfaces.

## Implemented

- GLES2 shader compile/link with driver logs on failure.
- Streaming vertex and index buffers; raw GPU-decode draws are rejected explicitly.
- PSP sprite pairs expanded to two triangles with GE flat-attribute semantics.
- CPU texture decoding for RGBA5650/5551/4444/8888 and CLUT4/8/16/32.
- Block-aligned PSP swizzle deswizzling and bounds-checked guest-memory snapshots.
- GLES2 texture upload with a last-texture upload cache, UV scale/offset and texture functions (modulate, decal, blend, replace, add).
- Alpha test with PSP comparison functions and reference mask.
- PSP viewport/scissor mapping, depth range, depth compare/write, culling and blend factors/equations.
- GE clear-mode draws with independent RGB/alpha write masks, blend/texture bypass and optional depth-buffer writes.
- `Gles2RenderBridge` installs draw and GE block-transfer sinks. Block transfers
  snapshot the full source rectangle before writing rows, preserving overlapping
  source/destination copies; invalid ranges and transfers over 16 MiB are rejected
  and exposed through `last_transfer_error()`. Detach it before either referenced
  object is destroyed.
- PSP through-mode coordinate conversion for a 480x272 target, frame clear/flush and resize.

## Remaining work

This is a backend seam and prototype, not a complete Android Yakumo port. It is
not yet installed into the upstream Android application/runtime. It does not
yet implement GE framebuffer aliasing/readback, GE block transfers, fog,
lighting, exact separate fixed-colour blend behavior, movie upload, UI/ImGui,
SDL event/input lifecycle or full raw-vertex GPU decode. DXT texture formats
are rejected rather than misread.

The caller must create and make a GLES2 EGL context current before
`initialize()`, and call `shutdown()` while that context is current. The
target is Android API 22 / ARMv7. CI compilation and physical Philips TV runtime
validation are separate acceptance steps.
