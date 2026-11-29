# HLE display integration contract

Pinned upstream: TeamGDB/Yakumo `b63d652d1fa79dcc8a3e392f2cbb27e3d985f7f4`.

This file records the exact integration boundary found in
`profiles/mhp3rd/host/hle/hle_media.cpp`. It is intentionally an integration
guide, not a claim that the upstream HLE has already been patched.

## 1. Own the bridge in MediaState

Under the renderer build guard, add a `std::unique_ptr<gpu::Gles2RenderBridge>`
to `MediaState`, alongside the existing Vulkan renderer pointer. The Android
startup path must create an EGL/GLES2 context first, initialize the bridge at
the drawable size, and keep that context current on the thread that executes
GE draws and presents.

Do not instantiate or initialize the bridge before the GLES context exists.

## 2. Forward sceDisplaySetFrameBuf

The pinned HLE handler in `register_display_ctrl` stores:

- `arg(ctx, 0)`: PSP guest framebuffer address;
- `arg(ctx, 1)`: framebuffer stride in pixels;
- `arg(ctx, 2)`: PSP pixel format.

Immediately after updating `media().display`, forward those same values:

```cpp
if (media().gles2_bridge) {
    media().gles2_bridge->set_psp_display_framebuffer(
        media().display.framebuffer,
        media().display.buffer_width,
        media().display.pixel_format);
}
```

Use the raw guest address. The bridge helper adds `0x04000000` when the
guest supplied a VRAM offset (high byte zero), matching upstream
`present_frame` normalization. Do not normalize it twice.

## 3. Route GE display-list execution

In `run_ge_list`, the Vulkan path currently installs a draw sink capturing
`VulkanRenderer` and `GuestMemory`. For the GLES2 path, attach the bridge to
the existing `GeState` and the current `Runtime::memory()` before
`ge.execute()`, then detach after execution, including exception paths. The backend now exposes
`scoped_attach(ge, memory)`: keep its returned guard in the same lexical scope
as `ge.execute()`. Its destructor detaches both callbacks during normal return
and stack unwinding.

```cpp
{
    bool finished = false;
    std::uint32_t next_pc = list.pc;
    const bool renderer_ok = media().gles2_bridge->execute_display_list(
        media().ge, rt.memory(), list.pc, list.stall, next_pc, finished);
    list.pc = next_pc;
    if (!renderer_ok) {
        const std::string &render_error = media().gles2_bridge->last_render_error();
        const std::string &transfer_error = media().gles2_bridge->last_transfer_error();
        log_once("gles2-ge-backend",
            "[gles2] GE backend failed: " +
            (!render_error.empty() ? render_error : transfer_error));
        finished = true;
    }
}
```

The guard must not outlive either `GeState` or `GuestMemory`. The bridge
installs both the decoded draw sink and the GE block-transfer sink, records
render/transfer failures, and exposes a checked `execute_display_list()` helper.
The HLE must inspect its return value before accepting the list as rendered.

The bridge intentionally does not enable `GeState::set_raw_vertices()` or
`set_skinning_replay()`: those are Vulkan GPU-decode paths. Leave raw decoding
disabled so `GeState` supplies software-decoded `DrawCall::vertices`; the GLES2
renderer consumes those vertices and their normals. Do not call
`renderer.gpu_decode()` or `renderer.skinning_replay()` in the GLES2 profile.

Photo-mode replay (`replay_frame`) also installs a Vulkan draw sink in this
revision; it needs a separate GLES2 replay path before photo mode can be
enabled. Keep it disabled for the first Android GLES2 integration.

## 4. Present only the selected target

At the game's `sceDisplaySetFrameBuf` flip, call `end_frame()` on the GLES2
bridge after the GE lists for that frame have completed. The renderer will
present only the FBO whose guest address, stride and format match the selected
display buffer. If the selected target was not rendered, it intentionally
does not substitute an unrelated last-drawn target.

The platform layer remains responsible for swapping the EGL window surface
after rendering. The backend's `end_frame()` draws to the current GLES
default framebuffer; it does not own SDL event pumping or EGL swap.

## 5. Known gap: CPU-produced display buffers

Upstream `present_frame` also supports framebuffers in main RAM (not EDRAM),
including CPU-produced movie frames, by calling Vulkan `upload_frame()`.
The GLES2 backend now exposes `end_frame(&rt.memory())`: it validates the
selected main-RAM range, decodes PSP 5650/5551/4444/8888 pixels using the
guest stride, uploads a dedicated GLES2 texture and presents it. It refuses
to use this fallback for a missing EDRAM render target, avoiding stale RAM.
The HLE still must call this overload at the display flip before movie frames
are integrated end-to-end.

## Integration checklist

- [ ] Android startup creates an EGL ES 2.0 context before bridge initialization.
- [ ] MediaState owns the bridge for the entire context lifetime.
- [ ] HLE `sceDisplaySetFrameBuf` forwards address, stride and format.
- [ ] GE draw and transfer sinks are attached only while Runtime/GeState are alive.
- [ ] GLES2 `end_frame()` runs at the guest display flip, followed by EGL swap.
- [x] Backend main-RAM framebuffer conversion/upload is implemented.
- [ ] HLE routes the display flip through `end_frame(&rt.memory())`.
- [ ] Vulkan-only photo replay, ImGui and UI paths are not called by the GLES2 build.

No game-ready APK or Philips MT5861 runtime compatibility is claimed by this
integration contract.
