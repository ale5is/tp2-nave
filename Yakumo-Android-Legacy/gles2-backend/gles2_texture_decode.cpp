#include "gles2_texture_decode.hpp"

#include <algorithm>
#include <cstring>
#include <limits>

namespace mhp3rd::gpu {
namespace {

std::uint32_t expand_5650(std::uint16_t value) {
    const std::uint32_t r = (value & 0x1fu) * 255u / 31u;
    const std::uint32_t g = ((value >> 5u) & 0x3fu) * 255u / 63u;
    const std::uint32_t b = ((value >> 11u) & 0x1fu) * 255u / 31u;
    return 0xff000000u | (b << 16u) | (g << 8u) | r;
}

std::uint32_t expand_5551(std::uint16_t value) {
    const std::uint32_t r = (value & 0x1fu) * 255u / 31u;
    const std::uint32_t g = ((value >> 5u) & 0x1fu) * 255u / 31u;
    const std::uint32_t b = ((value >> 10u) & 0x1fu) * 255u / 31u;
    const std::uint32_t a = ((value >> 15u) & 1u) * 255u;
    return (a << 24u) | (b << 16u) | (g << 8u) | r;
}

std::uint32_t expand_4444(std::uint16_t value) {
    const std::uint32_t r = (value & 0xfu) * 17u;
    const std::uint32_t g = ((value >> 4u) & 0xfu) * 17u;
    const std::uint32_t b = ((value >> 8u) & 0xfu) * 17u;
    const std::uint32_t a = ((value >> 12u) & 0xfu) * 17u;
    return (a << 24u) | (b << 16u) | (g << 8u) | r;
}

std::uint32_t read_u16(const std::uint8_t *p) {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8u);
}

std::uint32_t read_u32(const std::uint8_t *p) {
    return static_cast<std::uint32_t>(p[0]) |
        (static_cast<std::uint32_t>(p[1]) << 8u) |
        (static_cast<std::uint32_t>(p[2]) << 16u) |
        (static_cast<std::uint32_t>(p[3]) << 24u);
}

std::uint32_t palette_color(
    const TextureState &t, const std::uint8_t *clut, std::size_t bytes, std::uint32_t index, bool &ok) {
    const std::uint32_t entry = ((index >> t.clut_shift) & t.clut_mask) | (t.clut_offset << 4u);
    const std::size_t stride = t.clut_format == 3u ? 4u : 2u;
    if (entry > (std::numeric_limits<std::size_t>::max() / stride)) {
        ok = false;
        return 0u;
    }
    const std::size_t at = static_cast<std::size_t>(entry) * stride;
    if (clut == nullptr || at > bytes || stride > bytes - at) {
        ok = false;
        return 0u;
    }
    const std::uint32_t value = stride == 4u ? read_u32(clut + at) : read_u16(clut + at);
    switch (t.clut_format) {
    case 0u: return expand_5650(static_cast<std::uint16_t>(value));
    case 1u: return expand_5551(static_cast<std::uint16_t>(value));
    case 2u: return expand_4444(static_cast<std::uint16_t>(value));
    case 3u: return value;
    default: ok = false; return 0u;
    }
}

} // namespace

bool decode_gles2_texture(
    const TextureState &t,
    const std::uint8_t *texels,
    std::size_t texel_bytes,
    const std::uint8_t *clut,
    std::size_t clut_bytes,
    std::vector<std::uint32_t> &rgba) {
    const std::uint32_t width = t.width;
    const std::uint32_t height = t.height;
    if (texels == nullptr || width == 0u || height == 0u || width > 1024u || height > 1024u)
        return false;

    std::uint32_t bits = 0u;
    switch (t.format) {
    case TextureFormat::Rgba5650:
    case TextureFormat::Rgba5551:
    case TextureFormat::Rgba4444:
    case TextureFormat::Clut16: bits = 16u; break;
    case TextureFormat::Rgba8888:
    case TextureFormat::Clut32: bits = 32u; break;
    case TextureFormat::Clut8: bits = 8u; break;
    case TextureFormat::Clut4: bits = 4u; break;
    default: return false; // DXT blocks are deliberately not misread as linear texels.
    }

    const std::uint32_t buffer_width = std::max<std::uint32_t>(t.buffer_width, width);
    const std::uint64_t row_bytes_64 = (static_cast<std::uint64_t>(buffer_width) * bits + 7u) / 8u;
    if (row_bytes_64 == 0u || row_bytes_64 > std::numeric_limits<std::uint32_t>::max())
        return false;
    const std::uint32_t row_bytes = static_cast<std::uint32_t>(row_bytes_64);
    const std::uint64_t required = static_cast<std::uint64_t>(row_bytes) * height;
    if (required > texel_bytes || required > std::numeric_limits<std::size_t>::max())
        return false;

    if (t.swizzled && (row_bytes % 16u != 0u || height % 8u != 0u)) return false;
    std::vector<std::uint8_t> linear;
    const std::uint8_t *source = texels;
    if (t.swizzled) {
        linear.resize(static_cast<std::size_t>(required));
        const std::uint32_t block_columns = row_bytes / 16u;
        std::size_t offset = 0u;
        for (std::uint32_t block_row = 0; block_row < height / 8u; ++block_row) {
            for (std::uint32_t block_column = 0; block_column < block_columns; ++block_column) {
                for (std::uint32_t row = 0; row < 8u; ++row) {
                    const std::size_t destination =
                        static_cast<std::size_t>(block_row * 8u + row) * row_bytes +
                        static_cast<std::size_t>(block_column) * 16u;
                    if (offset + 16u > texel_bytes || destination + 16u > linear.size())
                        return false;
                    std::memcpy(linear.data() + destination, texels + offset, 16u);
                    offset += 16u;
                }
            }
        }
        source = linear.data();
    }

    rgba.assign(static_cast<std::size_t>(width) * height, 0xff000000u);
    bool palette_ok = true;
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::uint8_t *row = source + static_cast<std::size_t>(y) * row_bytes;
        for (std::uint32_t x = 0; x < width; ++x) {
            std::uint32_t color = 0xff000000u;
            switch (t.format) {
            case TextureFormat::Rgba5650:
            case TextureFormat::Rgba5551:
            case TextureFormat::Rgba4444: {
                const std::uint32_t value = read_u16(row + static_cast<std::size_t>(x) * 2u);
                color = t.format == TextureFormat::Rgba5650 ? expand_5650(static_cast<std::uint16_t>(value))
                    : t.format == TextureFormat::Rgba5551 ? expand_5551(static_cast<std::uint16_t>(value))
                                                          : expand_4444(static_cast<std::uint16_t>(value));
                break;
            }
            case TextureFormat::Rgba8888:
                color = read_u32(row + static_cast<std::size_t>(x) * 4u);
                break;
            case TextureFormat::Clut4: {
                const std::uint8_t packed = row[x / 2u];
                const std::uint32_t index = (x & 1u) != 0u ? packed >> 4u : packed & 0x0fu;
                color = palette_color(t, clut, clut_bytes, index, palette_ok);
                break;
            }
            case TextureFormat::Clut8:
                color = palette_color(t, clut, clut_bytes, row[x], palette_ok);
                break;
            case TextureFormat::Clut16:
                color = palette_color(t, clut, clut_bytes, read_u16(row + static_cast<std::size_t>(x) * 2u), palette_ok);
                break;
            case TextureFormat::Clut32:
                color = palette_color(t, clut, clut_bytes, read_u32(row + static_cast<std::size_t>(x) * 4u), palette_ok);
                break;
            default: return false;
            }
            if (!palette_ok) return false;
            rgba[static_cast<std::size_t>(y) * width + x] = color;
        }
    }
    return true;
}

} // namespace mhp3rd::gpu
