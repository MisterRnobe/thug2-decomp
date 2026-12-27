#pragma once
#include "engine/gfx/gpu.h"
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace render::metal {
// The game locks D3D-format rows. Packed 16-bit surfaces and palettes sample as BGRA on Metal.
struct FormatLayout {
    unsigned block_side;
    unsigned source_bytes;
    unsigned metal_bytes;
};
inline FormatLayout format_layout(uint32_t format)
{
    using namespace gpu_value;
    switch (format) {
    case kFormatDxt1:
        return {4, 8, 8};
    case kFormatDxt3:
    case kFormatDxt5:
        return {4, 16, 16};
    case kFormatA8R8G8B8:
    case kFormatX8R8G8B8:
        return {1, 4, 4};
    case kFormatA1R5G5B5:
    case kFormatX1R5G5B5:
    case kFormatR5G6B5:
        return {1, 2, 4};
    case kFormatP8:
        return {1, 1, 4};
    case kFormatA16B16G16R16F:
    case kFormatX16B16G16R16F:
        return {1, 8, 8};
    default:
        return {1, 0, 0};
    }
}
inline unsigned blocks(unsigned n, FormatLayout l) { return (n + l.block_side - 1) / l.block_side; }

inline void upload_row(uint32_t format, const uint8_t* src, uint8_t* dst, unsigned count)
{
    using namespace gpu_value;
    const auto layout = format_layout(format);
    if (layout.source_bytes == layout.metal_bytes) {
        std::memcpy(dst, src, count * layout.source_bytes);
        if (format == kFormatX8R8G8B8) {
            for (unsigned i = 0; i < count; ++i)
                dst[4 * i + 3] = 255;
        }
        return;
    }
    for (unsigned i = 0; i < count; ++i, dst += 4, src += layout.source_bytes) {
        if (format == kFormatP8) {
            dst[0] = dst[1] = dst[2] = *src;
            dst[3] = 255;
            continue;
        }
        uint16_t pixel;
        std::memcpy(&pixel, src, 2);
        const bool six = format == kFormatR5G6B5;
        const unsigned gm = six ? 63 : 31;
        dst[0] = ((pixel & 31) * 255 + 15) / 31;
        dst[1] = (((pixel >> 5) & gm) * 255 + gm / 2) / gm;
        dst[2] = (((pixel >> (six ? 11 : 10)) & 31) * 255 + 15) / 31;
        dst[3] = format != kFormatA1R5G5B5 || (pixel & 0x8000) ? 255 : 0;
    }
}

inline void download_row(uint32_t format, const uint8_t* src, uint8_t* dst, unsigned count)
{
    using namespace gpu_value;
    const auto layout = format_layout(format);
    if (layout.source_bytes == layout.metal_bytes) {
        std::memcpy(dst, src, count * layout.source_bytes);
        return;
    }
    for (unsigned i = 0; i < count; ++i, src += 4, dst += layout.source_bytes) {
        if (format == kFormatP8) {
            *dst = src[0];
            continue;
        }
        const bool six = format == kFormatR5G6B5;
        const unsigned green = (src[1] * (six ? 63 : 31) + 127) / 255;
        uint16_t pixel = (src[0] * 31 + 127) / 255 | (green << 5) | (((src[2] * 31 + 127) / 255) << (six ? 11 : 10));
        if (!six && (format == kFormatX1R5G5B5 || src[3] >= 128))
            pixel |= 0x8000;
        std::memcpy(dst, &pixel, 2);
    }
}
} // namespace render::metal
