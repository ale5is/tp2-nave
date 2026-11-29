#include "gles2_render_bridge.hpp"

namespace mhp3rd::gpu {

Gles2RenderBridge::~Gles2RenderBridge() { shutdown(); }

bool Gles2RenderBridge::initialize(std::uint32_t width, std::uint32_t height, std::string &error) {
    return renderer_.initialize(width, height, error);
}

void Gles2RenderBridge::attach(GeState &ge, const psprecomp::GuestMemory &memory) {
    detach();
    ge_ = &ge;
    ge_->set_draw_sink([this, &memory](const DrawCall &draw) {
        (void)renderer_.submit(draw, memory);
    });
}

void Gles2RenderBridge::detach() {
    if (ge_) ge_->set_draw_sink({});
    ge_ = nullptr;
}

void Gles2RenderBridge::shutdown() {
    detach();
    renderer_.shutdown();
}

void Gles2RenderBridge::begin_frame() { renderer_.begin_frame(); }
void Gles2RenderBridge::end_frame() { renderer_.end_frame(); }
bool Gles2RenderBridge::resize(std::uint32_t width, std::uint32_t height) {
    return renderer_.resize(width, height);
}

} // namespace mhp3rd::gpu
