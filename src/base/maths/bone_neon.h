#pragma once
#include <arm_neon.h>

namespace maths {
// Row vectors, matching the unmirrored skeleton transform. The cyclic
// permutations calculate all three diagonal and off-diagonal pairs at once.
inline void bone_matrix_neon(float* out, const float* rotation, const float* translation)
{
    const auto q = vld1q_f32(rotation);
    const auto xyz = vsetq_lane_f32(vgetq_lane_f32(q, 0), q, 3);
    const auto yzx = vextq_f32(xyz, xyz, 1);
    const auto zxy = vextq_f32(xyz, yzx, 2);
    const auto squares = vaddq_f32(vmulq_f32(yzx, yzx), vmulq_f32(zxy, zxy));
    const auto diagonal = vsubq_f32(vdupq_n_f32(1.f), vaddq_f32(squares, squares));
    const auto xy = vmulq_f32(xyz, yzx);
    const auto zw = vmulq_lane_f32(zxy, vget_high_f32(q), 1);
    const auto minus = vsubq_f32(xy, zw);
    const auto plus = vaddq_f32(xy, zw);
    const auto lower = vaddq_f32(plus, plus);
    const auto upper = vaddq_f32(minus, minus);
    vst1q_f32(out, (float32x4_t{diagonal[0], upper[0], lower[2], 0.f}));
    vst1q_f32(out + 4, (float32x4_t{lower[0], diagonal[1], upper[1], 0.f}));
    vst1q_f32(out + 8, (float32x4_t{upper[2], lower[1], diagonal[2], 0.f}));
    vst1q_f32(out + 12, vsetq_lane_f32(1.f, vld1q_f32(translation), 3));
}
} // namespace maths
