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

std::uint32_t decode_dxt_color(const std::uint8_t *block, std::uint32_t texel, bool allow_transparency) {
    const std::uint32_t indices = read_u32(block);
    const std::uint32_t selector = (indices >> (texel * 2u)) & 3u;
    const std::uint16_t endpoint0 = static_cast<std::uint16_t>(read_u16(block + 4u));
    const std::uint16_t endpoint1 = static_cast<std::uint16_t>(read_u16(block + 6u));
    const std::uint32_t color0 = expand_5650(endpoint0);
    const std::uint32_t color1 = expand_5650(endpoint1);
    const auto channel = [](std::uint32_t color, unsigned shift) {
        return (color >> shift) & 0xffu;
    };
    const bool four_colors = endpoint0 > endpoint1 || !allow_transparency;
    std::uint32_t r = 0u, g = 0u, b = 0u, a = 255u;
    switch (selector) {
    case 0u:
        r = channel(color0, 0u); g = channel(color0, 8u); b = channel(color0, 16u);
        break;
    case 1u:
        r = channel(color1, 0u); g = channel(color1, 8u); b = channel(color1, 16u);
        break;
    case 2u:
        if (four_colors) {
            r = (2u * channel(color0, 0u) + channel(color1, 0u)) / 3u;
            g = (2u * channel(color0, 8u) + channel(color1, 8u)) / 3u;
            b = (2u * channel(color0, 16u) + channel(color1, 16u)) / 3u;
        } else {
            r = (channel(color0, 0u) + channel(color1, 0u)) / 2u;
            g = (channel(color0, 8u) + channel(color1, 8u)) / 2u;
            b = (channel(color0, 16u) + channel(color1, 16u)) / 2u;
        }
        break;
    default:
        if (four_colors) {
            r = (channel(color0, 0u) + 2u * channel(color1, 0u)) / 3u;
            g = (channel(color0, 8u) + 2u * channel(color1, 8u)) / 3u;
            b = (channel(color0, 16u) + 2u * channel(color1, 16u)) / 3u;
        } else {
            a = 0u;
        }
        break;
    }
    return (a << 24u) | (b << 16u) | (g << 8u) | r;
}

std::uint32_t decode_dxt_alpha(const std::uint8_t *block, std::uint32_t texel, TextureFormat format) {
    if (format == TextureFormat::Dxt3) {
        const std::uint32_t row = texel / 4u;
        const std::uint32_t column = texel % 4u;
        const std::uint32_t packed = read_u16(block + 8u + row * 2u);
        return ((packed >> (column * 4u)) & 0x0fu) * 17u;
    }

    const std::uint64_t alpha_indices =
        static_cast<std::uint64_t>(read_u16(block + 12u)) |
        (static_cast<std::uint64_t>(read_u32(block + 8u)) << 16u);
    const std::uint32_t selector = static_cast<std::uint32_t>((alpha_indices >> (texel * 3u)) & 7u);
    const std::uint32_t alpha0 = block[14u];
    const std::uint32_t alpha1 = block[15u];
    if (selector == 0u) return alpha0;
    if (selector == 1u) return alpha1;
    if (alpha0 > alpha1)
        return ((8u - selector) * alpha0 + (selector - 1u) * alpha1) / 7u;
    if (selector < 6u)
        return ((6u - selector) * alpha0 + (selector - 1u) * alpha1) / 5u;
    return selector == 6u ? 0u : 255u;
}

bool decode_dxt_texture(
    const TextureState &t, const std::uint8_t *texels, std::size_t texel_bytes,
    std::vector<std::uint32_t> &rgba) {
    // PSP DXT uses its own 4x4 block-row layout; the GE swizzle flag does not reorder these blocks.
    const std::uint32_t width = t.width;
    const std::uint32_t height = t.height;
    const std::uint32_t buffer_width = std::max<std::uint32_t>(t.buffer_width, width);
    const std::uint32_t blocks_per_row = (buffer_width + 3u) / 4u;
    const std::uint32_t block_rows = (height + 3u) / 4u;
    const std::uint32_t block_bytes = t.format == TextureFormat::Dxt1 ? 8u : 16u;
    const std::uint64_t required = static_cast<std::uint64_t>(blocks_per_row) * block_rows * block_bytes;
    if (required > texel_bytes || required > std::numeric_limits<std::size_t>::max()) return false;

    rgba.assign(static_cast<std::size_t>(width) * height, 0xff000000u);
    for (std::uint32_t y = 0u; y < height; ++y) {
        for (std::uint32_t x = 0u; x < width; ++x) {
            const std::uint32_t block_x = x / 4u;
            const std::uint32_t block_y = y / 4u;
            const std::size_t block_offset =
                (static_cast<std::size_t>(block_y) * blocks_per_row + block_x) * block_bytes;
            const std::uint8_t *block = texels + block_offset;
            const std::uint32_t local_texel = (y & 3u) * 4u + (x & 3u);
            std::uint32_t color = decode_dxt_color(block, local_texel, t.format == TextureFormat::Dxt1);
            if (t.format != TextureFormat::Dxt1) {
                const std::uint32_t alpha = decode_dxt_alpha(block, local_texel, t.format);
                color = (color & 0x00ffffffu) | (alpha << 24u);
            }
            rgba[static_cast<std::size_t>(y) * width + x] = color;
        }
    }
    return true;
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
    if (t.format == TextureFormat::Dxt1 || t.format == TextureFormat::Dxt3 || t.format == TextureFormat::Dxt5)
        return decode_dxt_texture(t, texels, texel_bytes, rgba);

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
    default: return false; // Unknown formats are never reinterpreted as linear texels.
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


bool decode_gles2_display_framebuffer(
    const std::uint8_t *source,
    std::size_t source_bytes,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t stride,
    std::uint32_t pixel_format,
    std::vector<std::uint32_t> &rgba) {
    if (source == nullptr || width == 0u || height == 0u || width > stride ||
        width > 4096u || height > 4096u || stride > 4096u || pixel_format > 3u)
        return false;

    const std::uint32_t bytes_per_pixel = pixel_format == 3u ? 4u : 2u;
    const std::uint64_t required =
        static_cast<std::uint64_t>(stride) * height * bytes_per_pixel;
    const std::uint64_t pixel_count = static_cast<std::uint64_t>(width) * height;
    if (required > source_bytes || required > 16u * 1024u * 1024u ||
        pixel_count > std::numeric_limits<std::size_t>::max())
        return false;

    rgba.resize(static_cast<std::size_t>(pixel_count));
    for (std::uint32_t y = 0u; y < height; ++y) {
        const std::uint8_t *row = source +
            static_cast<std::size_t>(y) * stride * bytes_per_pixel;
        for (std::uint32_t x = 0u; x < width; ++x) {
            std::uint32_t color = 0u;
            if (pixel_format == 3u) {
                color = read_u32(row + static_cast<std::size_t>(x) * 4u);
            } else {
                const auto value = static_cast<std::uint16_t>(
                    read_u16(row + static_cast<std::size_t>(x) * 2u));
                if (pixel_format == 0u) color = expand_5650(value);
                else if (pixel_format == 1u) color = expand_5551(value);
                else color = expand_4444(value);
            }
            rgba[static_cast<std::size_t>(y) * width + x] = color;
        }
    }
    return true;
}

} // namespace mhp3rd::gpu
