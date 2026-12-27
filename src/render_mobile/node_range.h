#pragma once
#include "visibility.h"
#include "mobile_range.h"
#include "level_fast.h"
#include <arm_neon.h>

namespace render::mobile {
// Static BVH order. No per-frame gather. Fall back to the scalar predicate
// near the cutoff, where SIMD rounding could otherwise change a draw.
struct NodeRange {
    std::vector<float> spheres;
    std::vector<uint32_t> outside;
    void build(const Visibility& tree) {
        spheres.clear();
        tree.each_node([&](const Bounds& b) {
            for (float f : b.centre) spheres.push_back(f);
            spheres.push_back(b.radius);
        });
        outside.resize((spheres.size()/4 + 3) & ~size_t{3});
        spheres.resize(outside.size()*4);
    }
    void update(const std::array<float,3>& camera) {
        auto limit = vdupq_n_f32(mobile_range::metres * (100.f / 2.54f));
        for (size_t i = 0; i < outside.size(); i += 4) {
            auto b = vld4q_f32(spheres.data()+4*i);
            auto x = vsubq_f32(b.val[0], vdupq_n_f32(camera[0]));
            auto y = vsubq_f32(b.val[1], vdupq_n_f32(camera[1]));
            auto z = vsubq_f32(b.val[2], vdupq_n_f32(camera[2]));
            auto r = vaddq_f32(b.val[3], limit);
            auto d = vaddq_f32(vaddq_f32(vmulq_f32(x,x),vmulq_f32(y,y)),vmulq_f32(z,z));
            auto rr = vmulq_f32(r,r);
            auto near = vcleq_f32(vabdq_f32(d,rr),vmulq_n_f32(rr,0.00001f));
            // Distinguish near hits on either side from a definite rejection.
            vst1q_u32(outside.data()+i, vbslq_u32(near,vdupq_n_u32(1),vcgtq_f32(d,rr)));
        }
    }
};
}
