#include "gles2_renderer.hpp"

#include <array>
#include <cstddef>
#include <vector>
#include <algorithm>

namespace mhp3rd::gpu {
namespace {

struct GlesVertex {
    GLfloat position[4];
    GLubyte color[4];
};

constexpr char kVertexShader[] =
    "attribute vec4 a_position;\n"
    "attribute vec4 a_color;\n"
    "uniform mat4 u_mvp;\n"
    "varying vec4 v_color;\n"
    "void main(){ gl_Position=u_mvp*a_position; v_color=a_color; }\n";

constexpr char kFragmentShader[] =
    "precision mediump float;\n"
    "varying vec4 v_color;\n"
    "void main(){ gl_FragColor=v_color; }\n";

bool compile_shader(GLuint shader, const char *source, std::string &error) {
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok == GL_TRUE) return true;
    GLint length = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
    std::vector<char> log(static_cast<std::size_t>(std::max(length, 1)));
    glGetShaderInfoLog(shader, length, nullptr, log.data());
    error.assign(log.data());
    return false;
}

void multiply(const float *a, const float *b, float *out) {
    float result[16]{};
    for (int column = 0; column < 4; ++column)
        for (int row = 0; row < 4; ++row)
            for (int k = 0; k < 4; ++k)
                result[column * 4 + row] += a[k * 4 + row] * b[column * 4 + k];
    std::copy(result, result + 16, out);
}

GLenum primitive_mode(PrimitiveType type) {
    switch (type) {
    case PrimitiveType::Points: return GL_POINTS;
    case PrimitiveType::Lines: return GL_LINES;
    case PrimitiveType::LineStrip: return GL_LINE_STRIP;
    case PrimitiveType::Triangles: return GL_TRIANGLES;
    case PrimitiveType::TriangleStrip: return GL_TRIANGLE_STRIP;
    case PrimitiveType::TriangleFan: return GL_TRIANGLE_FAN;
    case PrimitiveType::Sprites: return GL_TRIANGLES;
    }
    return 0;
}

} // namespace

Gles2Renderer::~Gles2Renderer() { shutdown(); }

bool Gles2Renderer::create_program(std::string &error) {
    const GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    const GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    if (!vs || !fs) {
        error = "glCreateShader failed";
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return false;
    }
    if (!compile_shader(vs, kVertexShader, error) || !compile_shader(fs, kFragmentShader, error)) {
        glDeleteShader(vs);
        glDeleteShader(fs);
        return false;
    }
    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glBindAttribLocation(program_, 0, "a_position");
    glBindAttribLocation(program_, 1, "a_color");
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint linked = GL_FALSE;
    glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        GLint length = 0;
        glGetProgramiv(program_, GL_INFO_LOG_LENGTH, &length);
        std::vector<char> log(static_cast<std::size_t>(std::max(length, 1)));
        glGetProgramInfoLog(program_, length, nullptr, log.data());
        error.assign(log.data());
        glDeleteProgram(program_);
        program_ = 0;
        return false;
    }
    position_ = 0;
    color_ = 1;
    mvp_ = glGetUniformLocation(program_, "u_mvp");
    return mvp_ >= 0;
}

bool Gles2Renderer::initialize(std::uint32_t width, std::uint32_t height, std::string &error) {
    shutdown();
    if (!width || !height) {
        error = "Invalid GLES2 surface dimensions";
        return false;
    }
    width_ = width;
    height_ = height;
    if (!create_program(error)) {
        shutdown();
        return false;
    }
    glGenBuffers(1, &vertex_buffer_);
    glGenBuffers(1, &index_buffer_);
    if (!vertex_buffer_ || !index_buffer_) {
        error = "Unable to allocate GLES2 streaming buffers";
        shutdown();
        return false;
    }
    glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
    glDisable(GL_DITHER);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    return true;
}

void Gles2Renderer::shutdown() {
    if (index_buffer_) glDeleteBuffers(1, &index_buffer_);
    if (vertex_buffer_) glDeleteBuffers(1, &vertex_buffer_);
    if (program_) glDeleteProgram(program_);
    index_buffer_ = vertex_buffer_ = program_ = 0;
    position_ = color_ = mvp_ = -1;
}

bool Gles2Renderer::resize(std::uint32_t width, std::uint32_t height) {
    if (!width || !height) return false;
    width_ = width;
    height_ = height;
    glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
    return glGetError() == GL_NO_ERROR;
}

void Gles2Renderer::begin_frame() {
    glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Gles2Renderer::end_frame() {
    glFlush();
}

bool Gles2Renderer::submit(const DrawCall &draw) { return submit_impl(draw, false); }

bool Gles2Renderer::submit_impl(const DrawCall &draw, bool textured) {
    if (!ready() || draw.vertices.empty() || draw.vertices.size() > 65535u || draw.raw_vertices)
        return false;

    const GLenum mode = primitive_mode(draw.primitive);
    if (!mode) return false;

    const auto source_vertex = [&draw](std::size_t ordinal) -> const Vertex * {
        const std::size_t index = draw.indices.empty() ? ordinal : draw.indices[ordinal];
        return index < draw.vertices.size() ? &draw.vertices[index] : nullptr;
    };

    std::vector<Vertex> expanded_sprites;
    const std::vector<Vertex> *input_vertices = &draw.vertices;
    if (draw.primitive == PrimitiveType::Sprites) {
        const std::size_t count = draw.indices.empty() ? draw.vertices.size() : draw.indices.size();
        if ((count & 1u) != 0u) return false;
        expanded_sprites.reserve((count / 2u) * 6u);
        for (std::size_t i = 0; i + 1u < count; i += 2u) {
            const Vertex *first = source_vertex(i);
            const Vertex *second = source_vertex(i + 1u);
            if (!first || !second) return false;
            Vertex a = *first;
            const Vertex &b = *second;
            a.position[2] = b.position[2];
            a.color = b.color;
            a.normal = b.normal;
            Vertex top_right = b;
            top_right.position[1] = a.position[1];
            top_right.texcoord[1] = a.texcoord[1];
            Vertex bottom_left = a;
            bottom_left.position[1] = b.position[1];
            bottom_left.texcoord[1] = b.texcoord[1];
            expanded_sprites.push_back(a);
            expanded_sprites.push_back(top_right);
            expanded_sprites.push_back(b);
            expanded_sprites.push_back(a);
            expanded_sprites.push_back(b);
            expanded_sprites.push_back(bottom_left);
        }
        input_vertices = &expanded_sprites;
    }

    std::vector<GlesVertex> vertices;
    vertices.reserve(input_vertices->size());
    for (const Vertex &source : *input_vertices) {
        GlesVertex vertex{};
        if (draw.through) {
            vertex.position[0] = source.position[0] * (2.0f / 480.0f) - 1.0f;
            vertex.position[1] = 1.0f - source.position[1] * (2.0f / 272.0f);
            vertex.position[2] = source.position[2] * (1.0f / 65535.0f);
            vertex.position[3] = 1.0f;
        } else {
            std::copy(source.position.begin(), source.position.end(), vertex.position);
        }
        const std::uint32_t rgba = source.color;
        vertex.color[0] = static_cast<GLubyte>(rgba & 0xffu);
        vertex.color[1] = static_cast<GLubyte>((rgba >> 8u) & 0xffu);
        vertex.color[2] = static_cast<GLubyte>((rgba >> 16u) & 0xffu);
        vertex.color[3] = static_cast<GLubyte>((rgba >> 24u) & 0xffu);
        vertices.push_back(vertex);
    }

    float mvp[16];
    if (draw.through) {
        const float identity[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
        std::copy(identity, identity + 16, mvp);
    } else {
        float view_world[16];
        multiply(draw.view.data(), draw.world.data(), view_world);
        multiply(draw.projection.data(), view_world, mvp);
    }

    glUseProgram(program_);
    glUniformMatrix4fv(mvp_, 1, GL_FALSE, mvp);
    glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(GlesVertex)),
        vertices.data(), GL_STREAM_DRAW);
    glEnableVertexAttribArray(static_cast<GLuint>(position_));
    glEnableVertexAttribArray(static_cast<GLuint>(color_));
    glVertexAttribPointer(static_cast<GLuint>(position_), 4, GL_FLOAT, GL_FALSE, sizeof(GlesVertex),
        reinterpret_cast<const void *>(offsetof(GlesVertex, position)));
    glVertexAttribPointer(static_cast<GLuint>(color_), 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GlesVertex),
        reinterpret_cast<const void *>(offsetof(GlesVertex, color)));

    if (draw.depth.test_enabled) glEnable(GL_DEPTH_TEST);
    else glDisable(GL_DEPTH_TEST);
    glDepthMask(draw.depth.write_enabled ? GL_TRUE : GL_FALSE);
    if (draw.culling_enabled) {
        glEnable(GL_CULL_FACE);
        glFrontFace(draw.cull_clockwise ? GL_CW : GL_CCW);
    } else {
        glDisable(GL_CULL_FACE);
    }

    if (draw.primitive == PrimitiveType::Sprites || draw.indices.empty()) {
        glDrawArrays(mode, 0, static_cast<GLsizei>(vertices.size()));
    } else {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_buffer_);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(draw.indices.size() * sizeof(std::uint16_t)),
            draw.indices.data(), GL_STREAM_DRAW);
        glDrawElements(mode, static_cast<GLsizei>(draw.indices.size()), GL_UNSIGNED_SHORT, nullptr);
    }
    const GLenum result = glGetError();
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    return result == GL_NO_ERROR;
}

void Gles2Renderer::set_error(const char *operation) {
    last_error_ = operation;
}

} // namespace mhp3rd::gpu
