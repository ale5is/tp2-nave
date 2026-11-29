#pragma once

#include "ge_state.hpp"

#include <GLES2/gl2.h>
#include <cstdint>
#include <string>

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
    void begin_frame();
    void end_frame();

    [[nodiscard]] bool ready() const noexcept { return program_ != 0; }
    [[nodiscard]] const std::string &last_error() const noexcept { return last_error_; }

private:
    bool create_program(std::string &error);
    bool submit_impl(const DrawCall &draw, bool textured);
    void set_error(const char *operation);

    GLuint program_{};
    GLint position_{-1};
    GLint color_{-1};
    GLint mvp_{-1};
    GLuint vertex_buffer_{};
    GLuint index_buffer_{};
    std::uint32_t width_{480};
    std::uint32_t height_{272};
    std::string last_error_;
};

} // namespace mhp3rd::gpu
