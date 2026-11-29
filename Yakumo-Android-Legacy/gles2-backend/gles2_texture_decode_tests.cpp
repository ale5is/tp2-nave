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
    expect(out == std::vector<std::uint32_t>{0x000000ffu, 0x00000000u}, "4444 alpha expansion");

    const std::array<std::uint8_t, 2> indices{0x10, 0x00};
    const std::array<std::uint8_t, 8> palette{0x00,0x00,0xff,0xff, 0x1f,0x00,0xe0,0x07};
    t.width = 2;
    t.buffer_width = 2;
    t.format = TextureFormat::Clut4;
    t.clut_format = 3;
    t.clut_mask = 0x0f;
    expect(decode_gles2_texture(t, indices.data(), indices.size(), palette.data(), palette.size(), out), "CLUT4 decode");
    expect(out == std::vector<std::uint32_t>{0xffff0000u, 0xff0000ffu}, "CLUT4 low/high nibble ordering");

    const std::array<std::uint8_t, 8> short_data{};
    t.format = TextureFormat::Rgba8888;
    expect(!decode_gles2_texture(t, short_data.data(), short_data.size(), nullptr, 0, out), "short source rejected");
    t.format = TextureFormat::Dxt1;
    expect(!decode_gles2_texture(t, short_data.data(), short_data.size(), nullptr, 0, out), "DXT not misread as linear");

    std::cout << (failures == 0 ? "PASS" : "FAIL") << ": GLES2 texture decoder (" << failures << " failures)\n";
    return failures == 0 ? 0 : 1;
}
