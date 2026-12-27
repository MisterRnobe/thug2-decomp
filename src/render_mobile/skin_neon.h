#pragma once
#include "skin.h"
#include <arm_neon.h>

namespace render::mobile {
// Accumulate all four coordinates. Defer checking homogeneous W until
// the end of the mesh to avoid a NEON-to-scalar transfer for every bone.
template<class Matrix, class Output, class Source = SkinSource>
bool skin_neon(std::span<const uint8_t> bytes, unsigned influences, std::span<Matrix> palette,
               std::span<Output> output)
{
#pragma clang fp contract(off)
    if (influences < 1 || influences > 3 || bytes.size() / sizeof(Source) < output.size())
        return false;
    auto affine = vdupq_n_u32(~0u);
    auto src = bytes.data();
    for (auto& dst : output) {
        Source v;
        std::memcpy(&v, src, sizeof v);
        src += sizeof v;
        dst.bgra = v.bgra;
        static_assert(sizeof(dst.uv) <= sizeof(v.uv));
        std::memcpy(dst.uv, v.uv, sizeof(dst.uv));
        auto sum = vdupq_n_f32(0.f);
        const unsigned n = v.weights[0] == 1.f ? 1 : influences;
        for (unsigned j = 0; j < n; ++j) {
            if (j == 2 && !v.weights[2])
                continue;
            if (v.bones[j] >= palette.size())
                return false;
            const float* m = palette[v.bones[j]].data();
            const auto x = vmulq_n_f32(vld1q_f32(m), v.position[0]);
            const auto y = vmulq_n_f32(vld1q_f32(m + 4), v.position[1]);
            const auto z = vmulq_n_f32(vld1q_f32(m + 8), v.position[2]);
            const auto p = vaddq_f32(vaddq_f32(x, y), vaddq_f32(z, vld1q_f32(m + 12)));
            affine = vandq_u32(affine, vceqq_f32(p, vdupq_n_f32(1.f)));
            sum = vaddq_f32(sum, n == 1 ? p : vmulq_n_f32(p, v.weights[j]));
        }
        vst1_f32(dst.position, vget_low_f32(sum));
        vst1q_lane_f32(dst.position + 2, sum, 2);
    }
    return vgetq_lane_u32(affine, 3) || skin<Matrix, Output, Source>(bytes, influences, palette, output);
}
}
