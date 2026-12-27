#pragma once
#include <arm_neon.h>

namespace maths {
// Read all rows of B before writing any output. A temporary result also
// permits overlapping spans. Preserve the retail reduction order per row.
inline void multiply_neon(float* out, const float* a, const float* b)
{
    const auto b0 = vld1q_f32(b);
    const auto b1 = vld1q_f32(b + 4);
    const auto b2 = vld1q_f32(b + 8);
    const auto b3 = vld1q_f32(b + 12);
    float32x4_t result[4];
    for (int i = 0; i < 4; ++i) {
        const auto row = vld1q_f32(a + 4 * i);
        const auto p0 = vmulq_lane_f32(b0, vget_low_f32(row), 0);
        const auto p1 = vmulq_lane_f32(b1, vget_low_f32(row), 1);
        const auto p2 = vmulq_lane_f32(b2, vget_high_f32(row), 0);
        const auto p3 = vmulq_lane_f32(b3, vget_high_f32(row), 1);
        const auto sum = vaddq_f32(p0, p1);
        result[i] = (i == 0 || i == 3) ? vaddq_f32(sum, vaddq_f32(p2, p3)) : vaddq_f32(vaddq_f32(sum, p2), p3);
    }
    for (int i = 0; i < 4; ++i)
        vst1q_f32(out + i * 4, result[i]);
}
} // namespace maths
