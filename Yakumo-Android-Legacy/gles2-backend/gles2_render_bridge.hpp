#pragma once

#include "gles2_renderer.hpp"

namespace mhp3rd::gpu {

class Gles2RenderBridge {
public:
    Gles2RenderBridge() = default;
    ~Gles2RenderBridge();
    Gles2RenderBridge(const Gles2RenderBridge &) = delete;
    Gles2RenderBridge &operator=(const Gles2RenderBridge &) = delete;

    bool initialize(std::uint32_t width, std::uint32_t height, std::string &error);
    void attach(GeState &ge, psprecomp::GuestMemory &memory);
    [[nodiscard]] const std::string &last_transfer_error() const noexcept { return transfer_error_; }
    void detach();
    void shutdown();
    void begin_frame();
    void end_frame();
    bool select_display_framebuffer(std::uint32_t address, std::uint32_t stride, std::uint32_t format) {
        return renderer_.select_display_framebuffer(address, stride, format);
    }
    bool set_psp_display_framebuffer(std::uint32_t guest_address, std::uint32_t stride, std::uint32_t format) {
        const std::uint32_t address = (guest_address & 0xFF000000u) == 0u
            ? (guest_address | 0x04000000u) : guest_address;
        return renderer_.select_display_framebuffer(address, stride, format);
    }
    void clear_display_framebuffer() noexcept { renderer_.clear_display_framebuffer(); }
    bool resize(std::uint32_t width, std::uint32_t height);

    [[nodiscard]] Gles2Renderer &renderer() noexcept { return renderer_; }

private:
    Gles2Renderer renderer_;
    GeState *ge_{};
    psprecomp::GuestMemory *memory_{};
    std::string transfer_error_;
};

} // namespace mhp3rd::gpu
