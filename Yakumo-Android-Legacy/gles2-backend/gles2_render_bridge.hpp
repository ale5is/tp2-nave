#pragma once

#include "gles2_renderer.hpp"

#include <utility>

namespace mhp3rd::gpu {

class Gles2RenderBridge {
public:
    class ScopedAttachment {
    public:
        ScopedAttachment() = default;
        explicit ScopedAttachment(Gles2RenderBridge &bridge) : bridge_(&bridge) {}
        ~ScopedAttachment() { reset(); }
        ScopedAttachment(const ScopedAttachment &) = delete;
        ScopedAttachment &operator=(const ScopedAttachment &) = delete;
        ScopedAttachment(ScopedAttachment &&other) noexcept : bridge_(std::exchange(other.bridge_, nullptr)) {}
        ScopedAttachment &operator=(ScopedAttachment &&other) noexcept {
            if (this != &other) {
                reset();
                bridge_ = std::exchange(other.bridge_, nullptr);
            }
            return *this;
        }
        void reset() noexcept {
            if (bridge_ != nullptr) {
                bridge_->detach();
                bridge_ = nullptr;
            }
        }
    private:
        Gles2RenderBridge *bridge_{};
    };

    Gles2RenderBridge() = default;
    ~Gles2RenderBridge();
    Gles2RenderBridge(const Gles2RenderBridge &) = delete;
    Gles2RenderBridge &operator=(const Gles2RenderBridge &) = delete;

    bool initialize(std::uint32_t width, std::uint32_t height, std::string &error);
    void attach(GeState &ge, psprecomp::GuestMemory &memory);
    bool execute_display_list(GeState &ge, psprecomp::GuestMemory &memory,
        std::uint32_t pc, std::uint32_t stall, std::uint32_t &next_pc, bool &finished);
    [[nodiscard]] ScopedAttachment scoped_attach(GeState &ge, psprecomp::GuestMemory &memory) {
        attach(ge, memory);
        return ScopedAttachment(*this);
    }
    [[nodiscard]] const std::string &last_transfer_error() const noexcept { return transfer_error_; }
    [[nodiscard]] const std::string &last_render_error() const noexcept { return render_error_; }
    [[nodiscard]] bool healthy() const noexcept { return transfer_error_.empty() && render_error_.empty(); }
    void detach();
    void shutdown();
    void begin_frame();
    bool end_frame(const psprecomp::GuestMemory *memory = nullptr);
    bool select_display_framebuffer(std::uint32_t address, std::uint32_t stride, std::uint32_t format) {
        return renderer_.select_display_framebuffer(address, stride, format);
    }
    bool set_psp_display_framebuffer(std::uint32_t guest_address, std::uint32_t stride, std::uint32_t format) {
        if (guest_address == 0u) {
            renderer_.clear_display_framebuffer();
            return true;
        }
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
    std::string render_error_;
};

} // namespace mhp3rd::gpu
