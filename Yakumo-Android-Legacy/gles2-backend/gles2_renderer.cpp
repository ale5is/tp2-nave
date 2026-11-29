#include "gles2_renderer.hpp"
#include <GLES2/gl2ext.h>

#include <span>
#include <cstring>
#include <cstdint>
#include <cmath>

#include <array>
#include <cstddef>
#include <limits>
#include <vector>
#include <algorithm>

namespace mhp3rd::gpu {
namespace {

constexpr std::uint32_t kGuestSnapshotStride = 64u;

struct GlesVertex {
    GLfloat position[4];
    GLubyte color[4];
    GLfloat texcoord[2];
    GLfloat fog_depth;
    GLfloat normal[3];
};

constexpr char kVertexShader[] =
    "attribute vec4 a_position;\n"
    "attribute vec4 a_color;\n"
    "attribute vec2 a_texcoord;\n"
    "attribute float a_fog_depth;\n"
    "attribute vec3 a_normal;\n"
    "uniform mat4 u_mvp;\n"
    "uniform vec4 u_uv_transform;\n"
    "uniform mat4 u_world;\n"
    "uniform int u_lighting_enabled;\n"
    "uniform vec4 u_global_ambient;\n"
    "uniform vec4 u_material_ambient;\n"
    "uniform vec4 u_material_diffuse;\n"
    "uniform vec4 u_material_specular;\n"
    "uniform vec4 u_material_emissive;\n"
    "uniform vec4 u_material_flags;\n"
    "uniform vec4 u_light_position[4];\n"
    "uniform vec4 u_light_direction[4];\n"
    "uniform vec4 u_light_attenuation[4];\n"
    "uniform vec4 u_light_spot[4];\n"
    "uniform vec4 u_light_ambient[4];\n"
    "uniform vec4 u_light_diffuse[4];\n"
    "uniform vec4 u_light_specular[4];\n"
    "varying vec4 v_color;\n"
    "varying vec3 v_specular;\n"
    "varying vec2 v_texcoord;\n"
    "varying float v_fog_depth;\n"
    "float material_bit(float mask,float bit){ return mod(floor(mask/exp2(bit)),2.0); }\n"
    "void main(){\n"
    " vec4 position=vec4(a_position.xyz,1.0);\n"
    " vec4 world_position=u_world*position;\n"
    " v_color=a_color; v_specular=vec3(0.0);\n"
    " if(u_lighting_enabled!=0){\n"
    "  bool has_color=u_material_flags.x>0.5; float mask=u_material_flags.y;\n"
    "  vec4 ma=(has_color && material_bit(mask,0.0)>0.5)?a_color:u_material_ambient;\n"
    "  vec3 md=(has_color && material_bit(mask,1.0)>0.5)?a_color.rgb:u_material_diffuse.rgb;\n"
    "  vec3 ms=(has_color && material_bit(mask,2.0)>0.5)?a_color.rgb:u_material_specular.rgb;\n"
    "  vec3 n=mat3(u_world)*a_normal; float nl=dot(n,n); n=nl>0.0?n*inversesqrt(nl):vec3(0.0,0.0,1.0);\n"
    "  if(u_material_specular.w>0.5)n=-n;\n"
    "  vec3 sum=u_material_emissive.rgb+u_global_ambient.rgb*ma.rgb; vec3 specular=vec3(0.0);\n"
    "  for(int i=0;i<4;i++){ vec4 lp=u_light_position[i]; if(lp.w<0.5)continue;\n"
    "   vec4 ld=u_light_direction[i]; vec4 la=u_light_attenuation[i]; int type=int(ld.w+0.5); int kind=int(la.w+0.5);\n"
    "   vec3 to_light=lp.xyz; float attenuation=1.0;\n"
    "   if(type!=0){ to_light-=world_position.xyz; float distance_to_light=length(to_light);\n"
    "    attenuation=clamp(1.0/max(la.x+la.y*distance_to_light+la.z*distance_to_light*distance_to_light,1e-20),0.0,1.0); }\n"
    "   float light_length=dot(to_light,to_light); to_light=light_length>0.0?to_light*inversesqrt(light_length):vec3(0.0,0.0,1.0);\n"
    "   if(type==2){ vec3 axis=dot(ld.xyz,ld.xyz)>0.0?normalize(ld.xyz):vec3(0.0,0.0,1.0); float angle=dot(axis,-to_light);\n"
    "    attenuation*=angle>=u_light_spot[i].y?pow(max(angle,0.0),u_light_spot[i].x):0.0; }\n"
    "   float ndotl=dot(n,to_light); float diffuse=max(ndotl,0.0);\n"
    "   if(kind==2)diffuse=pow(diffuse,u_material_emissive.w);\n"
    "   sum+=(u_light_ambient[i].rgb*ma.rgb+u_light_diffuse[i].rgb*md*diffuse)*attenuation;\n"
    "   if(kind==1 && ndotl>=0.0){ vec3 half_vector=normalize(to_light+vec3(0.0,0.0,1.0));\n"
    "    specular+=u_light_specular[i].rgb*ms*pow(max(dot(n,half_vector),0.0),u_material_emissive.w)*attenuation; }\n"
    "  }\n"
    "  if(u_material_diffuse.w>0.5)v_specular=clamp(specular,0.0,1.0); else sum+=specular;\n"
    "  v_color=clamp(vec4(sum,u_global_ambient.a*ma.a),0.0,1.0);\n"
    " }\n"
    " gl_Position=u_mvp*a_position; v_texcoord=a_texcoord*u_uv_transform.xy+u_uv_transform.zw; v_fog_depth=a_fog_depth;\n"
    "}\n";

constexpr char kFragmentShader[] =
    "precision mediump float;\n"
    "varying vec4 v_color;\n"
    "varying vec3 v_specular;\n"
    "varying vec2 v_texcoord;\n"
    "uniform sampler2D u_texture;\n"
    "uniform int u_texture_enabled;\n"
    "uniform int u_texture_function;\n"
    "uniform int u_texture_alpha;\n"
    "uniform int u_alpha_test_enabled;\n"
    "uniform int u_alpha_test_function;\n"
    "uniform int u_alpha_test_reference;\n"
    "uniform int u_alpha_test_mask;\n"
    "uniform int u_fog_enabled;\n"
    "uniform float u_fog_end;\n"
    "uniform float u_fog_scale;\n"
    "uniform vec4 u_fog_color;\n"
    "varying float v_fog_depth;\n"
    "float masked_alpha(float v,int mask){ float a=floor(v*255.0+0.5); float outv=0.0; for(int i=0;i<8;i++){ float bitv=exp2(float(i)); if(mod(floor(float(mask)/bitv),2.0)>0.5 && mod(floor(a/bitv),2.0)>0.5) outv+=bitv; } return outv; }\n"
    "void main(){ vec4 c=v_color; if(u_texture_enabled!=0){ vec4 t=texture2D(u_texture,v_texcoord); if(u_texture_alpha==0)t.a=1.0; if(u_texture_function==0)c*=t; else if(u_texture_function==1)c=vec4(mix(c.rgb,t.rgb,t.a),c.a); else if(u_texture_function==2)c=vec4(mix(c.rgb,t.rgb,t.rgb),c.a*t.a); else if(u_texture_function==4)c=vec4(min(c.rgb+t.rgb,vec3(1.0)),c.a*t.a); else c=t; } if(u_alpha_test_enabled!=0){ float a=masked_alpha(c.a,u_alpha_test_mask); float r=masked_alpha(float(u_alpha_test_reference)/255.0,u_alpha_test_mask); bool pass=true; if(u_alpha_test_function==1)pass=false; else if(u_alpha_test_function==2)pass=(a==r); else if(u_alpha_test_function==3)pass=(a!=r); else if(u_alpha_test_function==4)pass=(a<r); else if(u_alpha_test_function==5)pass=(a<=r); else if(u_alpha_test_function==6)pass=(a>r); else if(u_alpha_test_function==7)pass=(a>=r); if(!pass)discard; } c.rgb=min(c.rgb+v_specular,vec3(1.0)); if(u_fog_enabled!=0){ float visibility=clamp((v_fog_depth+u_fog_end)*u_fog_scale,0.0,1.0); c.rgb=mix(u_fog_color.rgb,c.rgb,visibility); } gl_FragColor=c; }\n";

bool has_extension(const char *extensions, const char *wanted) {
    if (extensions == nullptr || wanted == nullptr || *wanted == '\0') return false;
    const std::size_t wanted_length = std::char_traits<char>::length(wanted);
    const char *cursor = extensions;
    while ((cursor = std::strstr(cursor, wanted)) != nullptr) {
        const bool left_boundary = cursor == extensions || cursor[-1] == ' ';
        const char after = cursor[wanted_length];
        const bool right_boundary = after == '\0' || after == ' ';
        if (left_boundary && right_boundary) return true;
        cursor += wanted_length;
    }
    return false;
}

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

GLenum compare_function(std::uint32_t function) {
    switch (function) {
    case 0u: return GL_NEVER;
    case 1u: return GL_ALWAYS;
    case 2u: return GL_EQUAL;
    case 3u: return GL_NOTEQUAL;
    case 4u: return GL_LESS;
    case 5u: return GL_LEQUAL;
    case 6u: return GL_GREATER;
    default: return GL_GEQUAL;
    }
}

GLenum blend_factor(std::uint32_t factor, bool source) {
    switch (factor) {
    case 0u: return source ? GL_DST_COLOR : GL_SRC_COLOR;
    case 1u: return source ? GL_ONE_MINUS_DST_COLOR : GL_ONE_MINUS_SRC_COLOR;
    case 2u: case 6u: return GL_SRC_ALPHA;
    case 3u: case 7u: return GL_ONE_MINUS_SRC_ALPHA;
    case 4u: case 8u: return GL_DST_ALPHA;
    case 5u: case 9u: return GL_ONE_MINUS_DST_ALPHA;
    case 10u: return GL_CONSTANT_COLOR;
    case 16u: return GL_ONE;
    case 17u: return GL_ZERO;
    case 18u: return GL_ONE_MINUS_CONSTANT_COLOR;
    default: return source ? GL_ONE : GL_ZERO;
    }
}

GLenum blend_equation(std::uint32_t equation) {
    switch (equation) {
    case 1u: return GL_FUNC_SUBTRACT;
    case 2u: return GL_FUNC_REVERSE_SUBTRACT;
    case 3u: return GL_MIN_EXT;
    case 4u: return GL_MAX_EXT;
    default: return GL_FUNC_ADD;
    }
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
    glBindAttribLocation(program_, 2, "a_texcoord");
    glBindAttribLocation(program_, 3, "a_fog_depth");
    glBindAttribLocation(program_, 4, "a_normal");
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
    texcoord_ = 2;
    mvp_ = glGetUniformLocation(program_, "u_mvp");
    sampler_ = glGetUniformLocation(program_, "u_texture");
    texture_enabled_ = glGetUniformLocation(program_, "u_texture_enabled");
    uv_transform_ = glGetUniformLocation(program_, "u_uv_transform");
    texture_function_ = glGetUniformLocation(program_, "u_texture_function");
    texture_alpha_ = glGetUniformLocation(program_, "u_texture_alpha");
    alpha_test_enabled_ = glGetUniformLocation(program_, "u_alpha_test_enabled");
    alpha_test_function_ = glGetUniformLocation(program_, "u_alpha_test_function");
    alpha_test_reference_ = glGetUniformLocation(program_, "u_alpha_test_reference");
    alpha_test_mask_ = glGetUniformLocation(program_, "u_alpha_test_mask");
    fog_enabled_ = glGetUniformLocation(program_, "u_fog_enabled");
    fog_end_ = glGetUniformLocation(program_, "u_fog_end");
    fog_scale_ = glGetUniformLocation(program_, "u_fog_scale");
    fog_color_ = glGetUniformLocation(program_, "u_fog_color");
    world_ = glGetUniformLocation(program_, "u_world");
    lighting_enabled_ = glGetUniformLocation(program_, "u_lighting_enabled");
    global_ambient_ = glGetUniformLocation(program_, "u_global_ambient");
    material_ambient_ = glGetUniformLocation(program_, "u_material_ambient");
    material_diffuse_ = glGetUniformLocation(program_, "u_material_diffuse");
    material_specular_ = glGetUniformLocation(program_, "u_material_specular");
    material_emissive_ = glGetUniformLocation(program_, "u_material_emissive");
    material_flags_ = glGetUniformLocation(program_, "u_material_flags");
    light_position_ = glGetUniformLocation(program_, "u_light_position[0]");
    light_direction_ = glGetUniformLocation(program_, "u_light_direction[0]");
    light_attenuation_ = glGetUniformLocation(program_, "u_light_attenuation[0]");
    light_spot_ = glGetUniformLocation(program_, "u_light_spot[0]");
    light_ambient_ = glGetUniformLocation(program_, "u_light_ambient[0]");
    light_diffuse_ = glGetUniformLocation(program_, "u_light_diffuse[0]");
    light_specular_ = glGetUniformLocation(program_, "u_light_specular[0]");
    return mvp_ >= 0 && sampler_ >= 0 && texture_enabled_ >= 0 && uv_transform_ >= 0 && texture_function_ >= 0 && texture_alpha_ >= 0 && alpha_test_enabled_ >= 0 && alpha_test_function_ >= 0 && alpha_test_reference_ >= 0 && alpha_test_mask_ >= 0 && fog_enabled_ >= 0 && fog_end_ >= 0 && fog_scale_ >= 0 && fog_color_ >= 0 && world_ >= 0 && lighting_enabled_ >= 0 && global_ambient_ >= 0 && material_ambient_ >= 0 && material_diffuse_ >= 0 && material_specular_ >= 0 && material_emissive_ >= 0 && material_flags_ >= 0 && light_position_ >= 0 && light_direction_ >= 0 && light_attenuation_ >= 0 && light_spot_ >= 0 && light_ambient_ >= 0 && light_diffuse_ >= 0 && light_specular_ >= 0;
}

bool Gles2Renderer::initialize(std::uint32_t width, std::uint32_t height, std::string &error) {
    shutdown();
    if (!width || !height) {
        error = "Invalid GLES2 surface dimensions";
        return false;
    }
    width_ = width;
    height_ = height;
    supports_blend_minmax_ = has_extension(
        reinterpret_cast<const char *>(glGetString(GL_EXTENSIONS)), "GL_EXT_blend_minmax");
    if (!create_program(error)) {
        shutdown();
        return false;
    }
    glGenBuffers(1, &vertex_buffer_);
    glGenBuffers(1, &index_buffer_);
    glGenTextures(1, &texture_);
    if (!vertex_buffer_ || !index_buffer_ || !texture_) {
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
    if (texture_) glDeleteTextures(1, &texture_);
    if (display_texture_) glDeleteTextures(1, &display_texture_);
    index_buffer_ = vertex_buffer_ = program_ = texture_ = display_texture_ = 0;
    display_texture_allocated_ = false;
    display_source_.clear();
    display_pixels_.clear();
    texture_key_valid_ = false;
    destroy_render_targets();
    has_last_target_ = false;
    position_ = color_ = texcoord_ = mvp_ = sampler_ = texture_enabled_ = -1;
    uv_transform_ = texture_function_ = texture_alpha_ = -1;
    alpha_test_enabled_ = alpha_test_function_ = alpha_test_reference_ = alpha_test_mask_ = -1;
    fog_enabled_ = fog_end_ = fog_scale_ = fog_color_ = -1;
    world_ = lighting_enabled_ = global_ambient_ = material_ambient_ = material_diffuse_ = -1;
    material_specular_ = material_emissive_ = material_flags_ = -1;
    light_position_ = light_direction_ = light_attenuation_ = light_spot_ = -1;
    light_ambient_ = light_diffuse_ = light_specular_ = -1;
}

bool Gles2Renderer::resize(std::uint32_t width, std::uint32_t height) {
    if (!width || !height) return false;
    width_ = width;
    height_ = height;
    destroy_render_targets();
    has_last_target_ = false;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
    return glGetError() == GL_NO_ERROR;
}

void Gles2Renderer::begin_frame() {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    has_last_target_ = false;
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
    glDepthRangef(0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

bool Gles2Renderer::end_frame(const psprecomp::GuestMemory *memory) {
    const bool presented = present_render_target(memory);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glFlush();
    if (glGetError() != GL_NO_ERROR) {
        set_error("GLES2 failed while completing the display frame");
        return false;
    }
    return presented;
}

bool Gles2Renderer::select_display_framebuffer(
    std::uint32_t address, std::uint32_t stride, std::uint32_t format) {
    if (address == 0u || stride < 480u || format > 3u) {
        set_error("Invalid PSP display framebuffer address, stride, or pixel format");
        return false;
    }
    display_target_address_ = address;
    display_target_stride_ = stride;
    display_target_format_ = format;
    has_display_target_ = true;
    last_error_.clear();
    return true;
}

void Gles2Renderer::clear_display_framebuffer() noexcept {
    display_target_address_ = 0u;
    display_target_stride_ = 0u;
    display_target_format_ = 0u;
    has_display_target_ = false;
}

void Gles2Renderer::destroy_render_targets() {
    for (auto &[address, target] : render_targets_) {
        (void)address;
        if (target.framebuffer) glDeleteFramebuffers(1, &target.framebuffer);
        if (target.depth_buffer) glDeleteRenderbuffers(1, &target.depth_buffer);
        if (target.color_texture) glDeleteTextures(1, &target.color_texture);
        if (target.sample_texture) glDeleteTextures(1, &target.sample_texture);
    }
    render_targets_.clear();
}

bool Gles2Renderer::bind_render_target(const DrawCall &draw, const psprecomp::GuestMemory *memory) {
    const std::uint32_t address = draw.target.color_address;
    if (address == 0u) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        has_last_target_ = false;
        return glGetError() == GL_NO_ERROR;
    }

    auto [it, inserted] = render_targets_.try_emplace(address);
    RenderTarget &target = it->second;
    if (inserted) {
        if (memory) snapshot_guest_words(target, address, *memory);
        target.stride = draw.target.color_stride;
        target.format = draw.target.color_format;
        glGenFramebuffers(1, &target.framebuffer);
        glGenTextures(1, &target.color_texture);
        glGenRenderbuffers(1, &target.depth_buffer);
        if (!target.framebuffer || !target.color_texture || !target.depth_buffer) {
            if (target.framebuffer) glDeleteFramebuffers(1, &target.framebuffer);
            if (target.color_texture) glDeleteTextures(1, &target.color_texture);
            if (target.depth_buffer) glDeleteRenderbuffers(1, &target.depth_buffer);
            render_targets_.erase(it);
            return false;
        }

        glBindTexture(GL_TEXTURE_2D, target.color_texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, static_cast<GLsizei>(width_),
            static_cast<GLsizei>(height_), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

        glBindRenderbuffer(GL_RENDERBUFFER, target.depth_buffer);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16,
            static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));

        glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
            target.color_texture, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
            target.depth_buffer);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE ||
            glGetError() != GL_NO_ERROR) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glDeleteFramebuffers(1, &target.framebuffer);
            glDeleteRenderbuffers(1, &target.depth_buffer);
            glDeleteTextures(1, &target.color_texture);
            render_targets_.erase(it);
            return false;
        }
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClearDepthf(1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    } else {
        target.stride = draw.target.color_stride;
        target.format = draw.target.color_format;
        glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer);
    }
    last_target_address_ = address;
    has_last_target_ = true;
    return glGetError() == GL_NO_ERROR;
}

bool Gles2Renderer::has_framebuffer_for_address(std::uint32_t address) const noexcept {
    const std::uint32_t wanted = psprecomp::GuestMemory::canonical(address);
    for (const auto &[base_address, target] : render_targets_) {
        if (!target.framebuffer || target.stride < 480u || target.format > 3u) continue;
        const std::uint32_t bytes_per_pixel = target.format == 3u ? 4u : 2u;
        const std::uint64_t byte_count =
            static_cast<std::uint64_t>(target.stride) * 272u * bytes_per_pixel;
        const std::uint32_t base = psprecomp::GuestMemory::canonical(base_address);
        if (wanted >= base && static_cast<std::uint64_t>(wanted - base) < byte_count)
            return true;
    }
    return false;
}

bool Gles2Renderer::read_back_framebuffer(
    std::uint32_t address, psprecomp::GuestMemory &memory) {
    const std::uint32_t wanted = psprecomp::GuestMemory::canonical(address);
    auto selected = render_targets_.end();
    for (auto it = render_targets_.begin(); it != render_targets_.end(); ++it) {
        const RenderTarget &target = it->second;
        if (!target.framebuffer || target.stride < 480u || target.format > 3u) continue;
        const std::uint32_t bytes_per_pixel = target.format == 3u ? 4u : 2u;
        const std::uint64_t byte_count =
            static_cast<std::uint64_t>(target.stride) * 272u * bytes_per_pixel;
        const std::uint32_t base = psprecomp::GuestMemory::canonical(it->first);
        if (wanted >= base && static_cast<std::uint64_t>(wanted - base) < byte_count &&
            (selected == render_targets_.end() ||
                target.draw_serial > selected->second.draw_serial)) {
            selected = it;
        }
    }
    if (selected == render_targets_.end()) return false;

    RenderTarget &target = selected->second;
    const std::uint32_t bytes_per_pixel = target.format == 3u ? 4u : 2u;
    const std::uint64_t target_bytes =
        static_cast<std::uint64_t>(target.stride) * 272u * bytes_per_pixel;
    if (target_bytes > 2u * 1024u * 1024u ||
        !memory.contains(selected->first, static_cast<std::size_t>(target_bytes)) ||
        width_ == 0u || height_ == 0u || width_ > 4096u || height_ > 4096u) {
        set_error("Framebuffer readback has an invalid guest-memory range or GLES surface size");
        return false;
    }

    const std::size_t source_bytes =
        static_cast<std::size_t>(width_) * height_ * 4u;
    std::vector<std::uint8_t> source(source_bytes);
    GLint previous_framebuffer = 0;
    GLint previous_pack_alignment = 4;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous_framebuffer);
    glGetIntegerv(GL_PACK_ALIGNMENT, &previous_pack_alignment);
    while (glGetError() != GL_NO_ERROR) {}
    glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_),
        GL_RGBA, GL_UNSIGNED_BYTE, source.data());
    const GLenum read_error = glGetError();
    glPixelStorei(GL_PACK_ALIGNMENT, previous_pack_alignment);
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previous_framebuffer));
    const GLenum restore_error = glGetError();
    if (read_error != GL_NO_ERROR || restore_error != GL_NO_ERROR) {
        set_error("glReadPixels failed while reading a PSP framebuffer");
        return false;
    }

    const std::size_t output_pixel_bytes = bytes_per_pixel;
    std::vector<std::uint8_t> output(
        static_cast<std::size_t>(480u) * 272u * output_pixel_bytes);
    for (std::uint32_t y = 0u; y < 272u; ++y) {
        const std::uint32_t source_y = height_ - 1u -
            std::min<std::uint32_t>(height_ - 1u, (y * height_) / 272u);
        for (std::uint32_t x = 0u; x < 480u; ++x) {
            const std::uint32_t source_x =
                std::min<std::uint32_t>(width_ - 1u, (x * width_) / 480u);
            const std::size_t source_offset =
                (static_cast<std::size_t>(source_y) * width_ + source_x) * 4u;
            const std::uint8_t r = source[source_offset];
            const std::uint8_t g = source[source_offset + 1u];
            const std::uint8_t b = source[source_offset + 2u];
            const std::uint8_t a = source[source_offset + 3u];
            const std::size_t output_offset =
                (static_cast<std::size_t>(y) * 480u + x) * output_pixel_bytes;
            if (target.format == 3u) {
                output[output_offset] = r;
                output[output_offset + 1u] = g;
                output[output_offset + 2u] = b;
                output[output_offset + 3u] = a;
            } else {
                std::uint16_t packed = 0u;
                if (target.format == 0u) {
                    packed = static_cast<std::uint16_t>((r >> 3u) |
                        ((g >> 2u) << 5u) | ((b >> 3u) << 11u));
                } else if (target.format == 1u) {
                    packed = static_cast<std::uint16_t>((r >> 3u) |
                        ((g >> 3u) << 5u) | ((b >> 3u) << 10u) | ((a >> 7u) << 15u));
                } else {
                    packed = static_cast<std::uint16_t>((r >> 4u) |
                        ((g >> 4u) << 4u) | ((b >> 4u) << 8u) | ((a >> 4u) << 12u));
                }
                output[output_offset] = static_cast<std::uint8_t>(packed & 0xffu);
                output[output_offset + 1u] = static_cast<std::uint8_t>(packed >> 8u);
            }
        }
    }

    for (std::uint32_t y = 0u; y < 272u; ++y) {
        const std::uint64_t row_address = static_cast<std::uint64_t>(selected->first) +
            static_cast<std::uint64_t>(y) * target.stride * bytes_per_pixel;
        const std::size_t row_bytes = static_cast<std::size_t>(480u) * bytes_per_pixel;
        if (row_address > std::numeric_limits<std::uint32_t>::max() ||
            !memory.contains(static_cast<std::uint32_t>(row_address), row_bytes)) {
            set_error("Framebuffer readback row crosses an invalid guest-memory region");
            return false;
        }
    }
    for (std::uint32_t y = 0u; y < 272u; ++y) {
        const std::uint32_t row_address = selected->first +
            y * target.stride * bytes_per_pixel;
        memory.copy_in(row_address, std::span<const std::uint8_t>(output).subspan(
            static_cast<std::size_t>(y) * 480u * bytes_per_pixel,
            static_cast<std::size_t>(480u) * bytes_per_pixel));
    }
    snapshot_guest_words(target, selected->first, memory);
    last_error_.clear();
    return true;
}

bool Gles2Renderer::snapshot_guest_words(
    RenderTarget &target, std::uint32_t address, const psprecomp::GuestMemory &memory) {
    const std::uint32_t bytes_per_pixel = target.format == 3u ? 4u : 2u;
    const std::uint64_t byte_count = static_cast<std::uint64_t>(target.stride) * 272u * bytes_per_pixel;
    if (target.stride < 480u || byte_count > 2u * 1024u * 1024u ||
        !memory.contains(address, static_cast<std::size_t>(byte_count))) return false;
    target.guest_words.clear();
    target.guest_words.reserve(static_cast<std::size_t>((byte_count + kGuestSnapshotStride - 1u) / kGuestSnapshotStride));
    for (std::uint32_t offset = 0u; offset + 4u <= byte_count; offset += kGuestSnapshotStride)
        target.guest_words.push_back(memory.load32(address + offset));
    target.guest_words_valid = !target.guest_words.empty();
    return target.guest_words_valid;
}

GLuint Gles2Renderer::framebuffer_texture_for(
    const DrawCall &draw, const psprecomp::GuestMemory &memory) {
    const auto format = static_cast<std::uint32_t>(draw.texture.format);
    if (draw.texture.swizzled || format > 3u || !draw.texture.width || !draw.texture.height)
        return 0u;

    const std::uint32_t texture_address = psprecomp::GuestMemory::canonical(draw.texture.address);
    RenderTarget *best = nullptr;
    std::uint32_t best_base = 0u;
    for (auto &[address, candidate] : render_targets_) {
        if (!candidate.framebuffer || !candidate.color_texture || !candidate.guest_words_valid)
            continue;
        const std::uint32_t bytes_per_pixel = candidate.format == 3u ? 4u : 2u;
        const std::uint32_t texture_bits = format == 3u ? 32u : 16u;
        if (texture_bits != bytes_per_pixel * 8u || draw.texture.buffer_width != candidate.stride)
            continue;
        const std::uint32_t base = psprecomp::GuestMemory::canonical(address);
        const std::uint64_t target_bytes =
            static_cast<std::uint64_t>(candidate.stride) * 272u * bytes_per_pixel;
        if (texture_address < base || static_cast<std::uint64_t>(texture_address - base) >= target_bytes)
            continue;
        const std::uint32_t offset = texture_address - base;
        if (offset % bytes_per_pixel != 0u) continue;
        if (!best || candidate.draw_serial > best->draw_serial) {
            best = &candidate;
            best_base = base;
        }
    }
    if (!best) return 0u;

    const std::uint32_t bytes_per_pixel = best->format == 3u ? 4u : 2u;
    const std::uint32_t pixel = (texture_address - best_base) / bytes_per_pixel;
    const std::uint32_t x = pixel % best->stride;
    const std::uint32_t y = pixel / best->stride;
    if (x >= 480u || y >= 272u || static_cast<std::uint32_t>(draw.texture.width) > best->stride - x ||
        static_cast<std::uint32_t>(draw.texture.height) > 272u - y)
        return 0u;

    const std::uint64_t texture_end = static_cast<std::uint64_t>(texture_address) +
        (static_cast<std::uint64_t>(draw.texture.height - 1u) * draw.texture.buffer_width +
            draw.texture.width) * bytes_per_pixel;
    for (std::size_t i = 0; i < best->guest_words.size(); ++i) {
        const std::uint64_t word_address = static_cast<std::uint64_t>(best_base) + i * kGuestSnapshotStride;
        if (word_address + 4u <= texture_address || word_address >= texture_end) continue;
        if (word_address > 0xFFFFFFFFu || !memory.contains(static_cast<std::uint32_t>(word_address), 4u) ||
            memory.load32(static_cast<std::uint32_t>(word_address)) != best->guest_words[i])
            return 0u;
    }

    if (!best->sample_texture) glGenTextures(1, &best->sample_texture);
    if (!best->sample_texture) return 0u;
    glBindFramebuffer(GL_FRAMEBUFFER, best->framebuffer);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, best->sample_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
        draw.texture.min_filter == 1u || draw.texture.min_filter == 3u ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
        draw.texture.mag_filter == 1u ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,
        draw.texture.wrap_s == 1u ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,
        draw.texture.wrap_t == 1u ? GL_REPEAT : GL_CLAMP_TO_EDGE);

    if (!best->sample_valid || best->sample_serial != best->draw_serial) {
        glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 0, 0,
            static_cast<GLsizei>(width_), static_cast<GLsizei>(height_), 0);
        if (glGetError() != GL_NO_ERROR) return 0u;
        best->sample_serial = best->draw_serial;
        best->sample_valid = true;
    }

    framebuffer_sample_uv_transform_[0] =
        draw.texture.scale_u * static_cast<float>(draw.texture.width) / 480.0f;
    framebuffer_sample_uv_transform_[1] =
        draw.texture.scale_v * static_cast<float>(draw.texture.height) / 272.0f;
    framebuffer_sample_uv_transform_[2] =
        (draw.texture.offset_u * static_cast<float>(draw.texture.width) + static_cast<float>(x)) / 480.0f;
    framebuffer_sample_uv_transform_[3] =
        (draw.texture.offset_v * static_cast<float>(draw.texture.height) + static_cast<float>(y)) / 272.0f;
    framebuffer_sample_uv_transform_valid_ = true;
    return best->sample_texture;
}

bool Gles2Renderer::present_render_target(const psprecomp::GuestMemory *memory) {
    if (!has_display_target_ && !has_last_target_) return false;

    GLuint present_texture = 0u;
    auto found = render_targets_.find(has_display_target_ ?
        display_target_address_ : last_target_address_);
    if (found == render_targets_.end()) {
        const std::uint32_t canonical = psprecomp::GuestMemory::canonical(
            has_display_target_ ? display_target_address_ : last_target_address_);
        for (auto it = render_targets_.begin(); it != render_targets_.end(); ++it) {
            if (psprecomp::GuestMemory::canonical(it->first) == canonical) {
                found = it;
                break;
            }
        }
    }

    if (found != render_targets_.end() && found->second.color_texture &&
        (!has_display_target_ ||
            (found->second.stride == display_target_stride_ &&
                found->second.format == display_target_format_))) {
        present_texture = found->second.color_texture;
    } else if (memory != nullptr && has_display_target_) {
        constexpr std::uint32_t kEdramBase = 0x04000000u;
        constexpr std::uint32_t kEdramSize = 0x00200000u;
        const std::uint32_t selected_address =
            psprecomp::GuestMemory::canonical(display_target_address_);
        if (selected_address >= kEdramBase &&
            static_cast<std::uint64_t>(selected_address) <
                static_cast<std::uint64_t>(kEdramBase) + kEdramSize) {
            set_error("Selected PSP EDRAM display target has no GLES2 render target; refusing stale guest-memory presentation");
            return false;
        }
        constexpr std::uint32_t kDisplayWidth = 480u;
        constexpr std::uint32_t kDisplayHeight = 272u;
        if (display_target_stride_ < kDisplayWidth || display_target_stride_ > 4096u ||
            display_target_format_ > 3u) {
            set_error("Invalid PSP main-memory display framebuffer dimensions or format");
            return false;
        }
        const std::uint32_t bytes_per_pixel = display_target_format_ == 3u ? 4u : 2u;
        const std::uint64_t byte_count =
            static_cast<std::uint64_t>(display_target_stride_) * kDisplayHeight * bytes_per_pixel;
        if (byte_count == 0u || byte_count > 16u * 1024u * 1024u ||
            !memory->contains(display_target_address_, static_cast<std::size_t>(byte_count))) {
            set_error("PSP main-memory display framebuffer is outside mapped guest memory");
            return false;
        }

        display_source_.resize(static_cast<std::size_t>(byte_count));
        memory->copy_out(display_target_address_, std::span<std::uint8_t>(display_source_));
        if (!decode_gles2_display_framebuffer(display_source_.data(), display_source_.size(),
                kDisplayWidth, kDisplayHeight, display_target_stride_,
                display_target_format_, display_pixels_)) {
            set_error("Unable to decode PSP main-memory display framebuffer");
            return false;
        }

        if (!display_texture_) glGenTextures(1, &display_texture_);
        if (!display_texture_) {
            set_error("Unable to allocate PSP display framebuffer texture");
            return false;
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, display_texture_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (!display_texture_allocated_) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, kDisplayWidth, kDisplayHeight,
                0, GL_RGBA, GL_UNSIGNED_BYTE, display_pixels_.data());
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kDisplayWidth, kDisplayHeight,
                GL_RGBA, GL_UNSIGNED_BYTE, display_pixels_.data());
        }
        if (glGetError() != GL_NO_ERROR) {
            set_error("GLES2 upload failed for PSP main-memory display framebuffer");
            return false;
        }
        display_texture_allocated_ = true;
        present_texture = display_texture_;
    } else {
        return false;
    }

    struct PresentVertex { GLfloat position[4]; GLubyte color[4]; GLfloat uv[2]; };
    constexpr PresentVertex quad[] = {
        {{-1.0f, -1.0f, 0.0f, 1.0f}, {255,255,255,255}, {0.0f, 1.0f}},
        {{ 1.0f, -1.0f, 0.0f, 1.0f}, {255,255,255,255}, {1.0f, 1.0f}},
        {{ 1.0f,  1.0f, 0.0f, 1.0f}, {255,255,255,255}, {1.0f, 0.0f}},
        {{-1.0f, -1.0f, 0.0f, 1.0f}, {255,255,255,255}, {0.0f, 1.0f}},
        {{ 1.0f,  1.0f, 0.0f, 1.0f}, {255,255,255,255}, {1.0f, 0.0f}},
        {{-1.0f,  1.0f, 0.0f, 1.0f}, {255,255,255,255}, {0.0f, 0.0f}}
    };
    const GLfloat identity[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
    glUseProgram(program_);
    glUniformMatrix4fv(mvp_, 1, GL_FALSE, identity);
    glUniform1i(sampler_, 0);
    glUniform1i(texture_enabled_, 1);
    glUniform4f(uv_transform_, 1.0f, 1.0f, 0.0f, 0.0f);
    glUniform1i(fog_enabled_, 0);
    glDisableVertexAttribArray(3);
    glVertexAttrib1f(3, 0.0f);
    glDisableVertexAttribArray(4);
    glVertexAttrib3f(4, 0.0f, 0.0f, 1.0f);
    glUniform1i(lighting_enabled_, 0);
    glUniform1i(texture_function_, 3);
    glUniform1i(texture_alpha_, 1);
    glUniform1i(alpha_test_enabled_, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, present_texture);
    glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STREAM_DRAW);
    glEnableVertexAttribArray(static_cast<GLuint>(position_));
    glEnableVertexAttribArray(static_cast<GLuint>(color_));
    glEnableVertexAttribArray(static_cast<GLuint>(texcoord_));
    glVertexAttribPointer(static_cast<GLuint>(position_), 4, GL_FLOAT, GL_FALSE, sizeof(PresentVertex),
        reinterpret_cast<const void *>(offsetof(PresentVertex, position)));
    glVertexAttribPointer(static_cast<GLuint>(color_), 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(PresentVertex),
        reinterpret_cast<const void *>(offsetof(PresentVertex, color)));
    glVertexAttribPointer(static_cast<GLuint>(texcoord_), 2, GL_FLOAT, GL_FALSE, sizeof(PresentVertex),
        reinterpret_cast<const void *>(offsetof(PresentVertex, uv)));
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    if (glGetError() != GL_NO_ERROR) {
        set_error("GLES2 draw failed while presenting the PSP display framebuffer");
        return false;
    }
    last_error_.clear();
    return true;
}

bool Gles2Renderer::submit(const DrawCall &draw) { return submit_impl(draw, false); }

bool Gles2Renderer::submit_impl(const DrawCall &draw, bool textured) {
    const GLuint pending_framebuffer_texture = framebuffer_sample_texture_;
    framebuffer_sample_texture_ = 0u;
    const bool pending_framebuffer_uv = framebuffer_sample_uv_transform_valid_;
    GLfloat pending_framebuffer_uv_transform[4]{};
    std::copy(framebuffer_sample_uv_transform_, framebuffer_sample_uv_transform_ + 4,
        pending_framebuffer_uv_transform);
    framebuffer_sample_uv_transform_valid_ = false;
    if (!ready() || draw.vertices.empty() || draw.vertices.size() > 65535u || draw.raw_vertices)
        return false;
    if (!bind_render_target(draw)) return false;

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

    float fog_view_world[16]{};
    if (!draw.through) multiply(draw.view.data(), draw.world.data(), fog_view_world);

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
        const std::uint32_t rgba = (!draw.has_vertex_color && !draw.lighting_enabled)
            ? draw.material_color : source.color;
        vertex.texcoord[0] = source.texcoord[0];
        vertex.texcoord[1] = source.texcoord[1];
        vertex.color[0] = static_cast<GLubyte>(rgba & 0xffu);
        vertex.color[1] = static_cast<GLubyte>((rgba >> 8u) & 0xffu);
        vertex.color[2] = static_cast<GLubyte>((rgba >> 16u) & 0xffu);
        vertex.color[3] = static_cast<GLubyte>((rgba >> 24u) & 0xffu);
        if (draw.fog.enabled && !draw.through) {
            float view_position[4]{};
            for (int row = 0; row < 4; ++row) {
                for (int column = 0; column < 4; ++column)
                    view_position[row] += fog_view_world[column * 4 + row] * source.position[column];
            }
            vertex.fog_depth = view_position[2];
        }
        std::copy(source.normal.begin(), source.normal.end(), vertex.normal);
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
    glUniformMatrix4fv(world_, 1, GL_FALSE, draw.world.data());
    const bool lit = draw.lighting_enabled && !draw.through && !draw.clear_mode;
    const auto unpack_color = [](std::uint32_t value, float alpha) {
        return std::array<GLfloat, 4>{
            static_cast<GLfloat>(value & 0xffu) / 255.0f,
            static_cast<GLfloat>((value >> 8u) & 0xffu) / 255.0f,
            static_cast<GLfloat>((value >> 16u) & 0xffu) / 255.0f, alpha};
    };
    const auto &lighting = draw.lighting;
    const auto global_ambient = unpack_color(lighting.ambient_color,
        static_cast<float>(lighting.ambient_alpha) / 255.0f);
    const auto material_ambient = unpack_color(draw.material_color,
        static_cast<float>(draw.material_color >> 24u) / 255.0f);
    const auto material_diffuse = unpack_color(lighting.material_diffuse, static_cast<float>(lighting.mode));
    const auto material_specular = unpack_color(lighting.material_specular, lighting.reverse_normals ? 1.0f : 0.0f);
    const auto material_emissive = unpack_color(lighting.material_emissive, lighting.specular_power);
    glUniform1i(lighting_enabled_, lit ? 1 : 0);
    glUniform4fv(global_ambient_, 1, global_ambient.data());
    glUniform4fv(material_ambient_, 1, material_ambient.data());
    glUniform4fv(material_diffuse_, 1, material_diffuse.data());
    glUniform4fv(material_specular_, 1, material_specular.data());
    glUniform4fv(material_emissive_, 1, material_emissive.data());
    const std::array<GLfloat, 4> material_flags{
        draw.has_vertex_color ? 1.0f : 0.0f, static_cast<float>(lighting.material_update), 0.0f, 0.0f};
    glUniform4fv(material_flags_, 1, material_flags.data());
    std::array<GLfloat, 16> light_position{}, light_direction{}, light_attenuation{}, light_spot{};
    std::array<GLfloat, 16> light_ambient{}, light_diffuse{}, light_specular{};
    for (std::size_t i = 0; i < lighting.lights.size(); ++i) {
        const auto &light = lighting.lights[i];
        const std::size_t base = i * 4u;
        light_position[base] = light.position[0]; light_position[base + 1u] = light.position[1];
        light_position[base + 2u] = light.position[2]; light_position[base + 3u] = light.enabled ? 1.0f : 0.0f;
        light_direction[base] = light.direction[0]; light_direction[base + 1u] = light.direction[1];
        light_direction[base + 2u] = light.direction[2]; light_direction[base + 3u] = static_cast<float>(light.type);
        light_attenuation[base] = light.attenuation[0]; light_attenuation[base + 1u] = light.attenuation[1];
        light_attenuation[base + 2u] = light.attenuation[2]; light_attenuation[base + 3u] = static_cast<float>(light.kind);
        light_spot[base] = light.spot_exponent; light_spot[base + 1u] = light.spot_cutoff;
        const auto ambient = unpack_color(light.ambient, 1.0f);
        const auto diffuse = unpack_color(light.diffuse, 1.0f);
        const auto specular = unpack_color(light.specular, 1.0f);
        for (std::size_t channel = 0; channel < 4u; ++channel) {
            light_ambient[base + channel] = ambient[channel];
            light_diffuse[base + channel] = diffuse[channel];
            light_specular[base + channel] = specular[channel];
        }
    }
    glUniform4fv(light_position_, 4, light_position.data());
    glUniform4fv(light_direction_, 4, light_direction.data());
    glUniform4fv(light_attenuation_, 4, light_attenuation.data());
    glUniform4fv(light_spot_, 4, light_spot.data());
    glUniform4fv(light_ambient_, 4, light_ambient.data());
    glUniform4fv(light_diffuse_, 4, light_diffuse.data());
    glUniform4fv(light_specular_, 4, light_specular.data());
    glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(GlesVertex)),
        vertices.data(), GL_STREAM_DRAW);
    glEnableVertexAttribArray(static_cast<GLuint>(position_));
    glEnableVertexAttribArray(static_cast<GLuint>(color_));
    glEnableVertexAttribArray(static_cast<GLuint>(texcoord_));
    glVertexAttribPointer(static_cast<GLuint>(position_), 4, GL_FLOAT, GL_FALSE, sizeof(GlesVertex),
        reinterpret_cast<const void *>(offsetof(GlesVertex, position)));
    glVertexAttribPointer(static_cast<GLuint>(color_), 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GlesVertex),
        reinterpret_cast<const void *>(offsetof(GlesVertex, color)));
    glVertexAttribPointer(static_cast<GLuint>(texcoord_), 2, GL_FLOAT, GL_FALSE, sizeof(GlesVertex),
        reinterpret_cast<const void *>(offsetof(GlesVertex, texcoord)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(GlesVertex),
        reinterpret_cast<const void *>(offsetof(GlesVertex, fog_depth)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(GlesVertex),
        reinterpret_cast<const void *>(offsetof(GlesVertex, normal)));

    glUniform1i(sampler_, 0);
    glUniform1i(texture_enabled_, textured && !draw.clear_mode ? 1 : 0);
    glUniform4f(uv_transform_, pending_framebuffer_uv ? pending_framebuffer_uv_transform[0] : draw.texture.scale_u, pending_framebuffer_uv ? pending_framebuffer_uv_transform[1] : draw.texture.scale_v, pending_framebuffer_uv ? pending_framebuffer_uv_transform[2] : draw.texture.offset_u, pending_framebuffer_uv ? pending_framebuffer_uv_transform[3] : draw.texture.offset_v);
    glUniform1i(texture_function_, static_cast<GLint>(draw.texture.function));
    glUniform1i(texture_alpha_, draw.texture.alpha_from_texture ? 1 : 0);
    glUniform1i(alpha_test_enabled_, draw.alpha_test.enabled && !draw.clear_mode ? 1 : 0);
    glUniform1i(alpha_test_function_, static_cast<GLint>(draw.alpha_test.function));
    glUniform1i(alpha_test_reference_, static_cast<GLint>(draw.alpha_test.reference & 0xffu));
    glUniform1i(alpha_test_mask_, static_cast<GLint>(draw.alpha_test.mask & 0xffu));
    glUniform1i(fog_enabled_, draw.fog.enabled && draw.fog.scale != 0.0f && !draw.through && !draw.clear_mode ? 1 : 0);
    glUniform1f(fog_end_, draw.fog.end);
    glUniform1f(fog_scale_, draw.fog.scale);
    const std::uint32_t fog_rgba = draw.fog.color;
    glUniform4f(fog_color_, static_cast<GLfloat>(fog_rgba & 0xffu) / 255.0f,
        static_cast<GLfloat>((fog_rgba >> 8u) & 0xffu) / 255.0f,
        static_cast<GLfloat>((fog_rgba >> 16u) & 0xffu) / 255.0f, 1.0f);
    if (textured) {
        glActiveTexture(GL_TEXTURE0);
        const GLuint selected_texture = pending_framebuffer_texture ? pending_framebuffer_texture : texture_;
        glBindTexture(GL_TEXTURE_2D, selected_texture);
    }
    if (draw.clear_mode) {
        glEnable(GL_DEPTH_TEST);
        glDepthMask((draw.clear_flags & 4u) != 0u ? GL_TRUE : GL_FALSE);
        glDepthFunc(GL_ALWAYS);
        glColorMask((draw.clear_flags & 1u) != 0u, (draw.clear_flags & 1u) != 0u,
            (draw.clear_flags & 1u) != 0u, (draw.clear_flags & 2u) != 0u);
    } else {
        if (draw.depth.test_enabled && !draw.through) glEnable(GL_DEPTH_TEST);
        else glDisable(GL_DEPTH_TEST);
        glDepthMask(draw.depth.write_enabled ? GL_TRUE : GL_FALSE);
        glDepthFunc(compare_function(draw.depth.function));
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }
    if (draw.blend.enabled && !draw.clear_mode) {
        if ((draw.blend.equation == 3u || draw.blend.equation == 4u) && !supports_blend_minmax_) {
            set_error("PSP MIN/MAX blend equation requires GL_EXT_blend_minmax");
            return false;
        }
        glEnable(GL_BLEND);
        glBlendColor(static_cast<GLfloat>(draw.blend.fixed_source & 0xffu) / 255.0f,
            static_cast<GLfloat>((draw.blend.fixed_source >> 8u) & 0xffu) / 255.0f,
            static_cast<GLfloat>((draw.blend.fixed_source >> 16u) & 0xffu) / 255.0f,
            static_cast<GLfloat>((draw.blend.fixed_source >> 24u) & 0xffu) / 255.0f);
        glBlendEquation(blend_equation(draw.blend.equation));
        glBlendFunc(blend_factor(draw.blend.source_factor, true),
            blend_factor(draw.blend.destination_factor, false));
    } else { glDisable(GL_BLEND); }
    if (draw.through) {
        glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
        glDepthRangef(0.0f, 1.0f);
    } else if (draw.viewport.x_scale != 0.0f && draw.viewport.y_scale != 0.0f) {
        const float scale_x = static_cast<float>(width_) / 480.0f;
        const float scale_y = static_cast<float>(height_) / 272.0f;
        const float viewport_x = (draw.viewport.x_offset - draw.viewport.offset_x -
            draw.viewport.x_scale) * scale_x;
        const float viewport_y = (draw.viewport.y_offset - draw.viewport.offset_y +
            draw.viewport.y_scale) * scale_y;
        const float viewport_width = 2.0f * draw.viewport.x_scale * scale_x;
        const float viewport_height = -2.0f * draw.viewport.y_scale * scale_y;
        if (viewport_width > 0.0f && viewport_height > 0.0f) {
            glViewport(static_cast<GLint>(viewport_x), static_cast<GLint>(viewport_y),
                static_cast<GLsizei>(viewport_width), static_cast<GLsizei>(viewport_height));
        } else {
            glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
        }
        if (draw.viewport.z_scale != 0.0f) {
            const float near_depth = std::clamp(
                (draw.viewport.z_offset - draw.viewport.z_scale) / 65535.0f, 0.0f, 1.0f);
            const float far_depth = std::clamp(
                (draw.viewport.z_offset + draw.viewport.z_scale) / 65535.0f, 0.0f, 1.0f);
            glDepthRangef(near_depth, far_depth);
        } else {
            glDepthRangef(0.0f, 1.0f);
        }
    } else {
        glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
        glDepthRangef(0.0f, 1.0f);
    }

    const std::uint32_t sx1 = std::min(draw.viewport.scissor_x1, 479u);
    const std::uint32_t sy1 = std::min(draw.viewport.scissor_y1, 271u);
    const std::uint32_t sx2 = std::min(std::max(draw.viewport.scissor_x2, sx1), 479u);
    const std::uint32_t sy2 = std::min(std::max(draw.viewport.scissor_y2, sy1), 271u);
    const GLint scissor_x = static_cast<GLint>(static_cast<float>(sx1) * width_ / 480.0f);
    const GLint scissor_y = static_cast<GLint>(static_cast<float>(271u - sy2) * height_ / 272.0f);
    const GLsizei scissor_width = static_cast<GLsizei>(
        static_cast<float>(sx2 - sx1 + 1u) * width_ / 480.0f);
    const GLsizei scissor_height = static_cast<GLsizei>(
        static_cast<float>(sy2 - sy1 + 1u) * height_ / 272.0f);
    glEnable(GL_SCISSOR_TEST);
    glScissor(scissor_x, scissor_y, std::max<GLsizei>(1, scissor_width),
        std::max<GLsizei>(1, scissor_height));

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
    if (has_last_target_) {
        const auto target = render_targets_.find(last_target_address_);
        if (target != render_targets_.end()) ++target->second.draw_serial;
    }
    return result == GL_NO_ERROR;
}


bool Gles2Renderer::submit(const DrawCall &draw, const psprecomp::GuestMemory &memory) {
    if (!ready()) return false;
    if (!draw.texture.enabled || draw.clear_mode) {
        if (!bind_render_target(draw, &memory)) return false;
        return submit_impl(draw, false);
    }
    if (!draw.texture.width || !draw.texture.height) return false;
    if (!bind_render_target(draw, &memory)) return false;
    framebuffer_sample_uv_transform_valid_ = false;
    framebuffer_sample_texture_ = framebuffer_texture_for(draw, memory);
    if (framebuffer_sample_texture_) return submit_impl(draw, true);
    std::uint64_t texel_size = 0u;
    if (draw.texture.format == TextureFormat::Dxt1 ||
        draw.texture.format == TextureFormat::Dxt3 ||
        draw.texture.format == TextureFormat::Dxt5) {
        const std::uint64_t buffer_width =
            std::max<std::uint32_t>(draw.texture.buffer_width, draw.texture.width);
        const std::uint64_t blocks_per_row = (buffer_width + 3u) / 4u;
        const std::uint64_t block_rows = (static_cast<std::uint64_t>(draw.texture.height) + 3u) / 4u;
        const std::uint64_t block_bytes = draw.texture.format == TextureFormat::Dxt1 ? 8u : 16u;
        texel_size = blocks_per_row * block_rows * block_bytes;
    } else {
        std::uint32_t bits = 0u;
        switch (draw.texture.format) {
        case TextureFormat::Rgba5650:
        case TextureFormat::Rgba5551:
        case TextureFormat::Rgba4444:
        case TextureFormat::Clut16: bits = 16u; break;
        case TextureFormat::Rgba8888:
        case TextureFormat::Clut32: bits = 32u; break;
        case TextureFormat::Clut8: bits = 8u; break;
        case TextureFormat::Clut4: bits = 4u; break;
        default: return false;
        }
        const std::uint64_t row_bytes =
            (static_cast<std::uint64_t>(std::max<std::uint32_t>(draw.texture.buffer_width, draw.texture.width)) * bits + 7u) / 8u;
        texel_size = row_bytes * draw.texture.height;
    }
    if (!texel_size || texel_size > 8u * 1024u * 1024u ||
        !memory.contains(draw.texture.address, static_cast<std::size_t>(texel_size))) return false;
    std::vector<std::uint8_t> texels(static_cast<std::size_t>(texel_size));
    memory.copy_out(draw.texture.address, std::span<std::uint8_t>(texels));

    std::vector<std::uint8_t> clut;
    const bool indexed = draw.texture.format == TextureFormat::Clut4 ||
        draw.texture.format == TextureFormat::Clut8 || draw.texture.format == TextureFormat::Clut16 ||
        draw.texture.format == TextureFormat::Clut32;
    if (indexed) {
        const std::size_t stride = draw.texture.clut_format == 3u ? 4u : 2u;
        const std::uint64_t entries = (static_cast<std::uint64_t>(draw.texture.clut_offset) << 4u) +
            static_cast<std::uint64_t>(draw.texture.clut_mask) + 1u;
        const std::uint64_t clut_size = std::max<std::uint64_t>(draw.texture.clut_max_bytes,
            std::min<std::uint64_t>(entries * stride, 1024u * stride));
        if (!clut_size || clut_size > 16384u ||
            !memory.contains(draw.texture.clut_address, static_cast<std::size_t>(clut_size))) return false;
        clut.resize(static_cast<std::size_t>(clut_size));
        memory.copy_out(draw.texture.clut_address, std::span<std::uint8_t>(clut));
    }

    std::uint64_t key = 1469598103934665603ull;
    const auto mix = [&key](std::uint64_t value) { key ^= value; key *= 1099511628211ull; };
    mix(draw.texture.address); mix(draw.texture.clut_address);
    mix(draw.texture.width); mix(draw.texture.height); mix(draw.texture.buffer_width);
    mix(static_cast<std::uint32_t>(draw.texture.format)); mix(draw.texture.clut_format);
    mix(draw.texture.clut_shift); mix(draw.texture.clut_mask); mix(draw.texture.clut_offset);
    mix(draw.texture.swizzled ? 1u : 0u);
    for (const auto byte : texels) mix(byte);
    for (const auto byte : clut) mix(byte);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
        draw.texture.min_filter == 1u || draw.texture.min_filter == 3u ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
        draw.texture.mag_filter == 1u ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,
        draw.texture.wrap_s == 1u ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,
        draw.texture.wrap_t == 1u ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    if (!texture_key_valid_ || key != texture_key_) {
        std::vector<std::uint32_t> pixels;
        if (!decode_gles2_texture(draw.texture, texels.data(), texels.size(),
                clut.empty() ? nullptr : clut.data(), clut.size(), pixels)) return false;
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, draw.texture.width, draw.texture.height,
            0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        if (glGetError() != GL_NO_ERROR) return false;
        texture_key_ = key;
        texture_key_valid_ = true;
    }
    return submit_impl(draw, true);
}

void Gles2Renderer::set_error(const char *operation) {
    last_error_ = operation;
}

} // namespace mhp3rd::gpu
