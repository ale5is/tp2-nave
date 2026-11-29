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
    void attach(GeState &ge, const psprecomp::GuestMemory &memory);
    void detach();
    void shutdown();
    void begin_frame();
    void end_frame();
    bool resize(std::uint32_t width, std::uint32_t height);

    [[nodiscard]] Gles2Renderer &renderer() noexcept { return renderer_; }

private:
    Gles2Renderer renderer_;
    GeState *ge_{};
};

} // namespace mhp3rd::gpu
