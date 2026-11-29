#include "gles2_texture_decode.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <vector>

using namespace mhp3rd::gpu;

namespace {
int failures = 0;
void expect(bool condition, const char *label) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}
}

int main() {
    std::vector<std::uint32_t> out;
    TextureState t{};
    t.width = 2;
    t.height = 1;
    t.buffer_width = 2;

    const std::array<std::uint8_t, 4> rgb565{0x1f, 0x00, 0xe0, 0x07};
    t.format = TextureFormat::Rgba5650;
    expect(decode_gles2_texture(t, rgb565.data(), rgb565.size(), nullptr, 0, out), "5650 decode");
    expect(out == std::vector<std::uint32_t>{0xff0000ffu, 0xff00ff00u}, "5650 channel expansion");

    const std::array<std::uint8_t, 4> rgba4444{0x0f, 0xf0, 0x00, 0x00};
    t.format = TextureFormat::Rgba4444;
    expect(decode_gles2_texture(t, rgba4444.data(), rgba4444.size(), nullptr, 0, out), "4444 decode");
    expect(out == std::vector<std::uint32_t>{0xff0000ffu, 0x00000000u}, "4444 alpha expansion");

    const std::array<std::uint8_t, 2> indices{0x10, 0x00};
    const std::array<std::uint8_t, 8> palette{0xff,0x00,0x00,0xff, 0x00,0xff,0x00,0xff};
    t.width = 2;
    t.buffer_width = 2;
    t.format = TextureFormat::Clut4;
    t.clut_format = 3;
    t.clut_mask = 0x0f;
    expect(decode_gles2_texture(t, indices.data(), indices.size(), palette.data(), palette.size(), out), "CLUT4 decode");
    expect(out == std::vector<std::uint32_t>{0xff0000ffu, 0xff00ff00u}, "CLUT4 low/high nibble ordering");

    const std::array<std::uint8_t, 4> short_data{};
    t.format = TextureFormat::Rgba8888;
    expect(!decode_gles2_texture(t, short_data.data(), short_data.size(), nullptr, 0, out), "short source rejected");
    t.format = TextureFormat::Dxt1;
    expect(!decode_gles2_texture(t, short_data.data(), short_data.size(), nullptr, 0, out), "DXT not misread as linear");

    t.width = 4;
    t.height = 4;
    t.buffer_width = 4;
    t.swizzled = false;
    const std::array<std::uint8_t, 8> dxt1_red{
        0x00, 0x00, 0x00, 0x00, 0x1f, 0x00, 0xe0, 0x07};
    t.format = TextureFormat::Dxt1;
    expect(decode_gles2_texture(t, dxt1_red.data(), dxt1_red.size(), nullptr, 0, out), "PSP DXT1 block decode");
    expect(out.size() == 16u && out.front() == 0xff0000ffu && out.back() == 0xff0000ffu,
        "PSP DXT1 index-first block and RGB565 endpoint order");

    const std::array<std::uint8_t, 16> dxt1_two_blocks{
        0x00, 0x00, 0x00, 0x00, 0x1f, 0x00, 0xe0, 0x07,
        0x00, 0x00, 0x00, 0x00, 0xe0, 0x07, 0x1f, 0x00};
    t.width = 5;
    t.height = 4;
    t.buffer_width = 8;
    expect(decode_gles2_texture(t, dxt1_two_blocks.data(), dxt1_two_blocks.size(), nullptr, 0, out),
        "PSP DXT1 multi-block row decode");
    expect(out.size() == 20u && out[0] == 0xff0000ffu && out[4] == 0xff00ff00u,
        "PSP DXT1 block-row stride and clipped edge");
    t.width = 4;
    t.height = 4;
    t.buffer_width = 4;

    const std::array<std::uint8_t, 8> dxt1_transparent{
        0xff, 0xff, 0xff, 0xff, 0x1f, 0x00, 0xff, 0xff};
    expect(decode_gles2_texture(t, dxt1_transparent.data(), dxt1_transparent.size(), nullptr, 0, out),
        "PSP DXT1 three-colour block decode");
    expect(out.front() == 0x00000000u, "PSP DXT1 transparent selector");

    const std::array<std::uint8_t, 16> dxt3_opaque{
        0x00, 0x00, 0x00, 0x00, 0x1f, 0x00, 0xe0, 0x07,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    t.format = TextureFormat::Dxt3;
    expect(decode_gles2_texture(t, dxt3_opaque.data(), dxt3_opaque.size(), nullptr, 0, out),
        "PSP DXT3 block decode");
    expect(out.front() == 0xff0000ffu, "PSP DXT3 alpha nibble expansion");

    const std::array<std::uint8_t, 16> dxt5_opaque{
        0x00, 0x00, 0x00, 0x00, 0x1f, 0x00, 0xe0, 0x07,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0x00};
    t.format = TextureFormat::Dxt5;
    expect(decode_gles2_texture(t, dxt5_opaque.data(), dxt5_opaque.size(), nullptr, 0, out),
        "PSP DXT5 block decode");
    expect(out.front() == 0xff0000ffu, "PSP DXT5 alpha endpoint and index order");

    t.swizzled = true;
    expect(decode_gles2_texture(t, dxt5_opaque.data(), dxt5_opaque.size(), nullptr, 0, out),
        "PSP DXT block layout is independent of GE swizzle flag");
    t.swizzled = false;


    const std::array<std::uint8_t, 12> display_5650{
        0x1f, 0x00, 0xe0, 0x07, 0xaa, 0xbb,
        0x00, 0xf8, 0x1f, 0x00, 0xcc, 0xdd};
    expect(decode_gles2_display_framebuffer(
        display_5650.data(), display_5650.size(), 2, 2, 3, 0, out),
        "PSP display 5650 decode with padded stride");
    expect(out == std::vector<std::uint32_t>{
        0xff0000ffu, 0xff00ff00u, 0xffff0000u, 0xff0000ffu},
        "PSP display 5650 row stride and channel order");

    const std::array<std::uint8_t, 4> display_5551{0x1f, 0x80, 0x1f, 0x00};
    expect(decode_gles2_display_framebuffer(
        display_5551.data(), display_5551.size(), 2, 1, 2, 1, out),
        "PSP display 5551 decode");
    expect(out == std::vector<std::uint32_t>{0xff0000ffu, 0x000000ffu},
        "PSP display 5551 alpha bit");

    const std::array<std::uint8_t, 4> display_4444{0x0f, 0xf0, 0x00, 0x00};
    expect(decode_gles2_display_framebuffer(
        display_4444.data(), display_4444.size(), 2, 1, 2, 2, out),
        "PSP display 4444 decode");
    expect(out == std::vector<std::uint32_t>{0xff0000ffu, 0x00000000u},
        "PSP display 4444 alpha nibble");

    const std::array<std::uint8_t, 8> display_8888{
        0x11, 0x22, 0x33, 0x44, 0xaa, 0xbb, 0xcc, 0xdd};
    expect(decode_gles2_display_framebuffer(
        display_8888.data(), display_8888.size(), 1, 1, 2, 3, out),
        "PSP display 8888 decode");
    expect(out == std::vector<std::uint32_t>{0x44332211u},
        "PSP display 8888 preserves guest RGBA byte order");
    expect(!decode_gles2_display_framebuffer(
        display_5650.data(), display_5650.size(), 4, 2, 3, 0, out),
        "PSP display width greater than stride rejected");
    expect(!decode_gles2_display_framebuffer(
        display_5650.data(), 2, 2, 2, 2, 0, out),
        "short PSP display framebuffer rejected");

    std::cout << (failures == 0 ? "PASS" : "FAIL") << ": GLES2 texture and display decoder (" << failures << " failures)\n";
    return failures == 0 ? 0 : 1;
}
