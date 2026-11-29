#include "gles2_render_bridge.hpp"

#include <algorithm>
#include <exception>
#include <stdexcept>
#include <limits>
#include <vector>

namespace mhp3rd::gpu {
namespace {

constexpr std::uint64_t kMaxTransferBytes = 16u * 1024u * 1024u;

bool transfer_extent(std::uint32_t base, std::uint32_t stride, std::uint32_t x,
    std::uint32_t y, std::uint32_t width, std::uint32_t height, std::uint32_t bytes_per_pixel,
    std::uint64_t &row_bytes, std::uint64_t &first_address) noexcept {
    if (width == 0u || height == 0u || bytes_per_pixel == 0u || bytes_per_pixel > 4u ||
        stride == 0u || static_cast<std::uint64_t>(x) + width > stride)
        return false;

    const std::uint64_t maximum = std::numeric_limits<std::uint64_t>::max();
    const std::uint64_t row_base_pixels = static_cast<std::uint64_t>(y) * stride;
    if (row_base_pixels > maximum - x) return false;
    const std::uint64_t row_start_pixels = row_base_pixels + x;
    const std::uint64_t final_row_pixels = static_cast<std::uint64_t>(height - 1u) * stride;
    if (row_start_pixels > maximum / bytes_per_pixel ||
        final_row_pixels > maximum / bytes_per_pixel)
        return false;

    row_bytes = static_cast<std::uint64_t>(width) * bytes_per_pixel;
    const std::uint64_t row_start_bytes = row_start_pixels * bytes_per_pixel;
    const std::uint64_t final_row_bytes = final_row_pixels * bytes_per_pixel;
    if (row_start_bytes > maximum - base) return false;
    first_address = static_cast<std::uint64_t>(base) + row_start_bytes;
    if (final_row_bytes > maximum - first_address ||
        row_bytes > maximum - first_address - final_row_bytes)
        return false;

    return row_bytes <= kMaxTransferBytes && row_bytes * height <= kMaxTransferBytes &&
        first_address + final_row_bytes + row_bytes <=
            static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max()) + 1u;
}

void copy_block_transfer(const BlockTransfer &transfer, psprecomp::GuestMemory &memory) {
    std::uint64_t row_bytes{};
    std::uint64_t source{};
    std::uint64_t destination{};
    if (!transfer_extent(transfer.source, transfer.source_stride, transfer.source_x, transfer.source_y,
            transfer.width, transfer.height, transfer.bytes_per_pixel, row_bytes, source) ||
        !transfer_extent(transfer.destination, transfer.destination_stride, transfer.destination_x,
            transfer.destination_y, transfer.width, transfer.height, transfer.bytes_per_pixel,
            row_bytes, destination))
        throw std::runtime_error("Invalid or oversized GE block transfer");

    const std::size_t row_size = static_cast<std::size_t>(row_bytes);
    const std::size_t total_size = row_size * static_cast<std::size_t>(transfer.height);
    for (std::uint32_t row = 0u; row < transfer.height; ++row) {
        const std::uint64_t source_address = source +
            static_cast<std::uint64_t>(row) * transfer.source_stride * transfer.bytes_per_pixel;
        const std::uint64_t destination_address = destination +
            static_cast<std::uint64_t>(row) * transfer.destination_stride * transfer.bytes_per_pixel;
        if (!memory.contains(static_cast<std::uint32_t>(source_address), row_size) ||
            !memory.contains(static_cast<std::uint32_t>(destination_address), row_size))
            throw std::runtime_error("GE block transfer crosses an invalid guest-memory region");
    }

    std::vector<std::uint8_t> snapshot(total_size);
    for (std::uint32_t row = 0u; row < transfer.height; ++row) {
        const std::uint64_t address = source +
            static_cast<std::uint64_t>(row) * transfer.source_stride * transfer.bytes_per_pixel;
        memory.copy_out(static_cast<std::uint32_t>(address),
            std::span<std::uint8_t>(snapshot).subspan(static_cast<std::size_t>(row) * row_size, row_size));
    }
    for (std::uint32_t row = 0u; row < transfer.height; ++row) {
        const std::uint64_t address = destination +
            static_cast<std::uint64_t>(row) * transfer.destination_stride * transfer.bytes_per_pixel;
        memory.copy_in(static_cast<std::uint32_t>(address),
            std::span<const std::uint8_t>(snapshot).subspan(static_cast<std::size_t>(row) * row_size, row_size));
    }
}

} // namespace

Gles2RenderBridge::~Gles2RenderBridge() { shutdown(); }

bool Gles2RenderBridge::initialize(std::uint32_t width, std::uint32_t height, std::string &error) {
    return renderer_.initialize(width, height, error);
}

void Gles2RenderBridge::attach(GeState &ge, psprecomp::GuestMemory &memory) {
    detach();
    ge_ = &ge;
    memory_ = &memory;
    transfer_error_.clear();
    render_error_.clear();
    ge_->set_draw_sink([this, &memory](const DrawCall &draw) {
        if (!renderer_.submit(draw, memory) && render_error_.empty()) {
            render_error_ = renderer_.last_error().empty()
                ? "GLES2 rejected a GE draw call"
                : renderer_.last_error();
        }
    });
    ge_->set_transfer_sink([this, &memory](const BlockTransfer &transfer) {
        try {
            if (renderer_.has_framebuffer_for_address(transfer.source) &&
                !renderer_.read_back_framebuffer(transfer.source, memory)) {
                const std::string detail = renderer_.last_error();
                throw std::runtime_error(detail.empty() ?
                    "Unable to read back the GE transfer source framebuffer" : detail);
            }
            copy_block_transfer(transfer, memory);
            transfer_error_.clear();
        } catch (const std::exception &error) {
            transfer_error_ = error.what();
        } catch (...) {
            transfer_error_ = "Unknown GE block-transfer failure";
        }
    });
}

bool Gles2RenderBridge::execute_display_list(GeState &ge, psprecomp::GuestMemory &memory,
    std::uint32_t pc, std::uint32_t stall, std::uint32_t &next_pc, bool &finished) {
    auto attachment = scoped_attach(ge, memory);
    (void)attachment;
    next_pc = ge.execute(memory, pc, stall, finished);
    return healthy();
}

void Gles2RenderBridge::detach() {
    if (ge_) {
        ge_->set_draw_sink({});
        ge_->set_transfer_sink({});
    }
    ge_ = nullptr;
    memory_ = nullptr;
}

void Gles2RenderBridge::shutdown() {
    detach();
    renderer_.shutdown();
}

void Gles2RenderBridge::begin_frame() { renderer_.begin_frame(); }
bool Gles2RenderBridge::end_frame(const psprecomp::GuestMemory *memory) { return renderer_.end_frame(memory); }
bool Gles2RenderBridge::resize(std::uint32_t width, std::uint32_t height) {
    return renderer_.resize(width, height);
}

} // namespace mhp3rd::gpu
