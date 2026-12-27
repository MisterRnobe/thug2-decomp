#pragma once
#include "engine/gfx/texel_decode.h"
#include <arm_neon.h>
#include <array>
#include <cstring>
#include <limits>

namespace render::mobile::dxt {
constexpr unsigned bc1 = 0x31545844, bc2 = 0x33545844, bc3 = 0x35545844;
inline bool supported(unsigned f) { return f == bc1 || f == bc2 || f == bc3; }

namespace detail {
// Each selector byte describes one row of four RGBA pixels. Look up all
// sixteen channel indices at once, then gather from the 16-byte palette.
alignas(16) inline constexpr auto selectors = [] {
    std::array<std::array<uint8_t,16>,256> table{};
    for (unsigned bits = 0; bits < 256; ++bits)
        for (unsigned j = 0; j < 16; ++j)
            table[bits][j] = ((bits >> (2*(j/4))) & 3)*4 + j%4;
    return table;
}();

using Pixel = std::array<uint8_t,4>;
inline Pixel rgb565(unsigned v)
{
    const unsigned r = v >> 11, g = (v >> 5) & 63, b = v & 31;
    return {uint8_t(r*8 + r/4), uint8_t(g*4 + g/16), uint8_t(b*8 + b/4), 255};
}

template<unsigned format>
inline void block(const uint8_t* src, Pixel* dst, unsigned width)
{
    const uint8_t* c = src + (format == bc1 ? 0 : 8);
    const unsigned a = c[0] | c[1]<<8, b = c[2] | c[3]<<8;
    const bool three = format == bc1 && a <= b;
    alignas(16) Pixel palette[4]{rgb565(a), rgb565(b), {}, {}};
    for (unsigned k = 0; k < 3; ++k) {
        const unsigned p = palette[0][k], q = palette[1][k];
        palette[2][k] = three ? (p+q)/2 : (2*p+q)/3;
        palette[3][k] = three ? 0 : (p+2*q)/3;
    }
    palette[2][3] = 255;
    palette[3][3] = three ? 0 : 255;
    const uint8x16_t colours = vld1q_u8(reinterpret_cast<const uint8_t*>(palette));
    const uint8x8x2_t lut = {{vget_low_u8(colours), vget_high_u8(colours)}};
    uint8_t alpha[8]{};
    if constexpr (format == bc3) {
        const unsigned x = src[0], y = src[1], denom = x > y ? 7 : 5;
        alpha[0] = x;
        alpha[1] = y;
        for (unsigned i = 1; i < denom; ++i)
            alpha[i+1] = ((denom-i)*x + i*y) / denom;
        if (x <= y) alpha[7] = 255;
    }
    for (unsigned row = 0; row < 4; ++row) {
        const auto indices = vld1q_u8(selectors[c[4+row]].data());
        auto rgba = vcombine_u8(vtbl2_u8(lut, vget_low_u8(indices)), vtbl2_u8(lut, vget_high_u8(indices)));
        if constexpr (format != bc1) {
            uint32_t values;
            if constexpr (format == bc2) {
                unsigned n = src[2*row] | src[2*row+1]<<8;
                values = ((n & 15) | (n & 240)<<4 | (n & 3840)<<8 | (n & 61440)<<12)*17u;
            } else {
                // A 12-bit row always fits in two bytes, including the last row.
                const auto* r = src + 2 + row*3/2;
                unsigned n = (r[0] | r[1]<<8) >> ((row & 1)*4);
                values = alpha[n&7] | alpha[(n>>3)&7]<<8 | alpha[(n>>6)&7]<<16 | uint32_t(alpha[(n>>9)&7])<<24;
            }
            const auto lanes = vmovl_u8(vreinterpret_u8_u32(vdup_n_u32(values)));
            const auto alphas = vshlq_n_u32(vmovl_u16(vget_low_u16(lanes)), 24);
            rgba = vbslq_u8(vreinterpretq_u8_u32(vdupq_n_u32(0xff000000)), vreinterpretq_u8_u32(alphas), rgba);
        }
        vst1q_u8(reinterpret_cast<uint8_t*>(dst + row*width), rgba);
    }
}
template<unsigned format>
void rows(unsigned width, unsigned height, const uint8_t* src, unsigned pitch, Pixel* dst)
{
    constexpr unsigned size = format == bc1 ? 8 : 16;
    for (unsigned y = 0; y < height; y += 4)
        for (unsigned x = 0; x < width; x += 4)
            block<format>(src + size_t(y/4)*pitch + x/4*size, dst + size_t(y)*width + x, width);
}
} // namespace detail

// Only full little-endian blocks. Callers use the engine decoder for edge
// blocks, other formats and unsupported layouts.
inline bool decode(unsigned format, unsigned w, unsigned h, std::span<const uint8_t> bytes,
                   unsigned pitch, texel::Image& out)
{
    if (!supported(format) || !w || !h || (w|h)%4 || !pitch ||
        w/4 > pitch/(format == bc1 ? 8 : 16) || h/4 > bytes.size()/pitch ||
        w > out.texels.max_size()/h)
        return false;
    out.width = w;
    out.height = h;
    out.texels.resize(size_t(w)*h);
    const auto run = format == bc1 ? detail::rows<bc1> : format == bc2 ? detail::rows<bc2> : detail::rows<bc3>;
    run(w, h, bytes.data(), pitch, out.texels.data());
    return true;
}
}
