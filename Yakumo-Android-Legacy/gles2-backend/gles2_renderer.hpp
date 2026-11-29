#pragma once

#include "ge_state.hpp"
#include "gles2_texture_decode.hpp"
#include "psprecomp/guest_memory.hpp"

#include <GLES2/gl2.h>
#include <cstdint>
#include <string>
#include <vector>
#include <map>

namespace mhp3rd::gpu {

class Gles2Renderer {
public:
    Gles2Renderer() = default;
    ~Gles2Renderer();
    Gles2Renderer(const Gles2Renderer &) = delete;
    Gles2Renderer &operator=(const Gles2Renderer &) = delete;

    bool initialize(std::uint32_t width, std::uint32_t height, std::string &error);
    void shutdown();
    bool resize(std::uint32_t width, std::uint32_t height);
    bool submit(const DrawCall &draw);
    bool submit(const DrawCall &draw, const psprecomp::GuestMemory &memory);
    [[nodiscard]] bool has_framebuffer_for_address(std::uint32_t address) const noexcept;
    bool read_back_framebuffer(std::uint32_t address, psprecomp::GuestMemory &memory);
    void begin_frame();
    void end_frame(const psprecomp::GuestMemory *memory = nullptr);
    bool select_display_framebuffer(std::uint32_t address, std::uint32_t stride, std::uint32_t format);
    void clear_display_framebuffer() noexcept;

    [[nodiscard]] bool ready() const noexcept { return program_ != 0; }
    [[nodiscard]] const std::string &last_error() const noexcept { return last_error_; }

private:
    bool create_program(std::string &error);
    bool submit_impl(const DrawCall &draw, bool textured);
    struct RenderTarget {
        GLuint framebuffer{};
        GLuint color_texture{};
        GLuint depth_buffer{};
        GLuint sample_texture{};
        std::uint64_t draw_serial{};
        std::uint64_t sample_serial{};
        bool sample_valid{};
        bool guest_words_valid{};
        std::vector<std::uint32_t> guest_words;
        std::uint32_t stride{512};
        std::uint32_t format{3};
    };
    bool bind_render_target(const mhp3rd::gpu::DrawCall &draw, const psprecomp::GuestMemory *memory = nullptr);
    void destroy_render_targets();
    void present_render_target(const psprecomp::GuestMemory *memory);
    GLuint framebuffer_texture_for(const DrawCall &draw, const psprecomp::GuestMemory &memory);
    bool snapshot_guest_words(RenderTarget &target, std::uint32_t address, const psprecomp::GuestMemory &memory);
    void set_error(const char *operation);

    GLuint program_{};
    GLint position_{-1};
    GLint color_{-1};
    GLint texcoord_{-1};
    GLint mvp_{-1};
    GLint sampler_{-1};
    GLint texture_enabled_{-1};
    GLint uv_transform_{-1};
    GLint texture_function_{-1};
    GLint texture_alpha_{-1};
    GLint alpha_test_enabled_{-1};
    GLint alpha_test_function_{-1};
    GLint alpha_test_reference_{-1};
    GLint alpha_test_mask_{-1};
    GLint fog_enabled_{-1};
    GLint fog_end_{-1};
    GLint fog_scale_{-1};
    GLint fog_color_{-1};
    GLint world_{-1};
    GLint lighting_enabled_{-1};
    GLint global_ambient_{-1};
    GLint material_ambient_{-1};
    GLint material_diffuse_{-1};
    GLint material_specular_{-1};
    GLint material_emissive_{-1};
    GLint material_flags_{-1};
    GLint light_position_{-1};
    GLint light_direction_{-1};
    GLint light_attenuation_{-1};
    GLint light_spot_{-1};
    GLint light_ambient_{-1};
    GLint light_diffuse_{-1};
    GLint light_specular_{-1};
    GLuint vertex_buffer_{};
    GLuint index_buffer_{};
    GLuint texture_{};
    GLuint display_texture_{};
    bool display_texture_allocated_{};
    std::vector<std::uint8_t> display_source_;
    std::vector<std::uint32_t> display_pixels_;
    GLuint framebuffer_sample_texture_{};
    GLfloat framebuffer_sample_uv_transform_[4]{};
    bool framebuffer_sample_uv_transform_valid_{};
    std::uint64_t texture_key_{};
    bool texture_key_valid_{};
    std::uint32_t width_{480};
    std::uint32_t height_{272};
    std::map<std::uint32_t, RenderTarget> render_targets_;
    std::uint32_t last_target_address_{};
    bool has_last_target_{};
    std::uint32_t display_target_address_{};
    std::uint32_t display_target_stride_{};
    std::uint32_t display_target_format_{};
    bool has_display_target_{};
    bool supports_blend_minmax_{};
    std::string last_error_;
};

} // namespace mhp3rd::gpu
