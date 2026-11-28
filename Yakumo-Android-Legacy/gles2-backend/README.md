# GLES2 backend prototype

This directory contains the first backend implementation against Yakumo's existing
`mhp3rd::gpu::DrawCall` interface.

## Implemented in this checkpoint

- GLES2 shader compile/link with driver logs on failure.
- Streaming vertex and index buffers (no persistent large allocations).
- CPU-decoded vertices only; raw GPU-decode draws are rejected explicitly.
- PSP through-mode coordinate conversion for a 480x272 target.
- Object-space MVP transform using the existing world/view/projection matrices.
- Vertex colour, indexed and non-indexed primitive submission.
- Basic depth-test/write and culling state.
- Surface resize and frame clear/flush.

## Deliberate limitations

This is not yet wired into the upstream renderer or Android app. It does not
implement texture upload/sampling, PSP blend equations, alpha test, fog,
lighting, sprites expansion, framebuffer aliases/readback, GE block transfers,
movie upload, UI/ImGui or SDL event/input handling. Draws using raw vertex data
and sprites return false instead of being silently misrendered.

The caller must create and make a GLES2 EGL context current before
`initialize()`, and must call `shutdown()` while that context is current.
The implementation uses only GLES2 API calls and is intended for the Android
API 22 / ARMv7 target; actual NDK compilation and device validation remain
separate acceptance steps.
