# GLES2 backend prototype

This directory contains the first backend implementation against Yakumo's existing
`mhp3rd::gpu::DrawCall` interface.

## Implemented in this checkpoint

- GLES2 shader compile/link with driver logs on failure.
- Streaming vertex and index buffers (no persistent large allocations).
- CPU-decoded vertices only; raw GPU-decode draws are rejected explicitly.
- PSP sprite pairs are expanded to two triangles with the GE's second-vertex flat attributes.
- Standalone CPU texture decoder for 5650/5551/4444/8888 and CLUT4/8/16/32, including PSP swizzle layout where block-aligned.
- Bounds checks for source payloads and palette accesses; DXT formats fail explicitly instead of being decoded incorrectly.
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


The caller must create and make a GLES2 EGL context current before
`initialize()`, and must call `shutdown()` while that context is current.
The implementation uses only GLES2 API calls and is intended for the Android
API 22 / ARMv7 target; actual NDK compilation and device validation remain
separate acceptance steps.
