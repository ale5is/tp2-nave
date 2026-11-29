#pragma once

#include "ge_state.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace mhp3rd::gpu {

// Converts a copied PSP GE texture payload to RGBA8888 words (R in the low byte).
// CLUT bytes must contain the first palette entries in the format selected by
// TextureState::clut_format. The caller owns guest-memory reads and cache policy.
bool decode_gles2_texture(
    const TextureState &texture,
    const std::uint8_t *texels,
    std::size_t texel_bytes,
    const std::uint8_t *clut,
    std::size_t clut_bytes,
    std::vector<std::uint32_t> &rgba);

// Decodes a PSP display framebuffer (formats 5650, 5551, 4444 or 8888)
// into RGBA8888 words. Source rows use the PSP pixel stride, not visible width.
bool decode_gles2_display_framebuffer(
    const std::uint8_t *source,
    std::size_t source_bytes,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t stride,
    std::uint32_t pixel_format,
    std::vector<std::uint32_t> &rgba);

} // namespace mhp3rd::gpu
