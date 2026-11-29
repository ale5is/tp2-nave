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
    bool resize(std::uint32_t width, std::uint32_t height);

    [[nodiscard]] Gles2Renderer &renderer() noexcept { return renderer_; }

private:
    Gles2Renderer renderer_;
    GeState *ge_{};
    psprecomp::GuestMemory *memory_{};
    std::string transfer_error_;
};

} // namespace mhp3rd::gpu
