# OpenGL ES 2.0 renderer port specification

This document translates the verified Vulkan renderer/shader design into an implementation plan for the Philips QM152E. It is a design note, not a claim that the backend exists.

## Why shader translation is not a search-and-replace

The pinned Vulkan shaders use GLSL 450 and several features that are absent from OpenGL ES 2.0 / GLSL ES 1.00:

| Upstream Vulkan GLSL feature | GLES 2.0 replacement |
|---|---|
| `#version 450` | `#version 100` |
| `layout(location=...) in/out` | `attribute` in vertex shaders, `varying` between stages |
| Descriptor sets / bindings | Explicit texture-unit and uniform binding in host code |
| Push-constant blocks | Individual uniforms or packed uniform vectors |
| Uniform/storage buffer blocks | Ordinary uniforms; vertex attributes/VBOs; CPU-side decoding where necessary |
| `uint`, `uvec`, bitwise operations | CPU decode or carefully bounded float arithmetic; do not assume integer shader support |
| `gl_VertexIndex`, `gl_InstanceIndex` | Explicit vertex/index buffers and draw offsets |
| `flat` interpolation | GLES2 has no core flat interpolation; avoid relying on it or use a compatible encoding |
| `textureSize` | Pass texture dimensions as uniforms |
| `fwidth` | Optional `OES_standard_derivatives`; provide a no-derivatives fallback |
| Specialization constants | Uniforms or separate shader variants |
| SPIR-V compiled by glslang | Runtime/asset GLSL ES source compiled by the GLES driver |

## Initial GLES2 rendering architecture

1. **Context and surface:** create an SDL Android GLES 2.0 context and verify the actual context version/extensions at runtime. Fail with a readable diagnostic if context creation fails.
2. **PSP framebuffer target:** allocate an RGBA texture and framebuffer object for each active guest framebuffer; attach a depth renderbuffer when required. Check framebuffer completeness after creation.
3. **Vertex path:** start with Yakumo's CPU vertex decoding in `ge_state.cpp`. Upload decoded positions, UVs, colors and normals to GLES2 vertex attributes. Do not port the Vulkan raw-vertex compute/storage-buffer path to the first GLES2 milestone.
4. **GE shader:** port the standard transformed-vertex path first. Supply matrices, viewport, environment/fog, texture state and alpha-test parameters as ordinary uniforms.
5. **Textures:** preserve Yakumo's PSP texture decode/cache code initially; upload supported decoded formats as GLES2 textures. Implement palette and swizzle handling on CPU where needed. Respect GLES2 NPOT texture restrictions.
6. **Fixed-function state emulation:** map depth test/write, culling, blend factors, scissor, viewport and supported alpha tests to GLES2 state. Emulate unsupported PSP alpha comparison modes in the fragment shader.
7. **Presentation:** draw a full-screen triangle/quad to the default framebuffer, including aspect/rotation handling, using a separate small ES 1.00-compatible shader pair.
8. **UI:** ImGui's existing Vulkan backend cannot be used. First get the game scene drawing; then add or adapt an SDL renderer / GLES2 ImGui backend and verify font/texture uploads.

## First milestone scope

The first backend milestone should deliberately omit advanced features:
- no GPU vertex decode;
- no frame interpolation;
- no sharp-bilinear derivative path;
- no HD replacement texture packs until basic texture upload is stable;
- no expensive post-processing.

The target is a stable title/menu image at native PSP resolution (480x272), not parity with the Vulkan renderer.

## GLES2 device limits to query, not guess

At startup, log:
- `GL_VERSION`, `GL_RENDERER`, `GL_VENDOR`, `GLSL_VERSION`;
- `GL_MAX_TEXTURE_SIZE`, `GL_MAX_TEXTURE_IMAGE_UNITS`, `GL_MAX_VERTEX_ATTRIBS`;
- framebuffer extension support and `GL_OES_standard_derivatives`;
- actual framebuffer completeness and shader compile/link logs.

Mali-450 implementations vary by driver. Treat extension support and limits as runtime facts.

## Memory strategy for a 1 GiB TV

- Keep the 480x272 render target as the default; do not allocate large supersampled targets.
- Bound the texture cache and expose cache usage/eviction counters.
- Avoid retaining duplicate decoded and uploaded copies of large textures.
- Decode/upload assets incrementally and avoid loading all overlays simultaneously unless the loader requires it.
- Keep audio/movie buffers bounded; test with movies disabled as a diagnostic build, not as the final feature set.
- Build one overlay library at a time and measure peak memory during load transitions.

## Acceptance gates

- GLES2 context is created on the actual TV.
- All baseline shaders compile and link on the TV driver.
- A known test triangle and texture render correctly to an FBO.
- A PSP framebuffer can be presented without Vulkan symbols or libraries.
- Title screen and menus render with correct alpha/depth/blending.
- No claim of playable status until village, mission, audio, save and reload are tested on the target.
