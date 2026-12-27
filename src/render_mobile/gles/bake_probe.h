#pragma once
#ifdef IPAD_BAKE_POTENTIAL_PROBE
#include "render_mobile/geometry.h"
#include <cmath>
#include <cstring>

namespace render { struct MeshRef; }
namespace render::mobile::bake {
enum Kind : unsigned { single, late, dynamic, animated, reflection, state, layout, alpha,
                       shared, small, large, changed, kinds };
constexpr bool candidate(Kind kind)
{
#ifdef IPAD_BAKE_WIDE
    if (kind == large) return true;
#endif
    return kind == shared || kind == small;
}
struct Record {
    Kind kind{single};
    const void* material{};
};
struct Frame {
    unsigned meshes[kinds]{};
    unsigned migrated{};
};
inline Frame current{};
Record inspect(const MeshRef& mesh, bool latePass);

// An upper bound, not a proof of bakeability: independent UVs can overlap.
// Check every vertex, including unused ones, to err on the conservative side.
inline Kind classify(const MeshView& v, unsigned passes, bool constantAlpha, unsigned w, unsigned h)
{
    if (!v.count || passes < 2 || passes > 4 || !w || !h || v.stride < 8 * passes ||
        v.colour > v.stride - 4 || v.uv > v.stride - 8 * passes ||
        v.count > v.bytes.size() / v.stride) return layout;
    float low[2]{}, high[2]{};
    // Keep a mask of integer repeat factors still possible on each axis.
    unsigned scales[4][2] = {};
    for (unsigned j = 1; j < passes; ++j) scales[j][0] = scales[j][1] = 7;
    for (unsigned i = 0; i < v.count; ++i) {
        const auto* p = v.bytes.data() + size_t(i) * v.stride;
        if (constantAlpha && p[v.colour+3] != v.bytes[v.colour+3]) return alpha;
        float uv[8];
        std::memcpy(uv, p + v.uv, passes * 8);
        for (unsigned k = 0; k < passes * 2; ++k)
            if (!std::isfinite(uv[k])) return layout;
        for (unsigned axis = 0; axis < 2; ++axis) {
            if (!i || uv[axis] < low[axis]) low[axis] = uv[axis];
            if (!i || uv[axis] > high[axis]) high[axis] = uv[axis];
            for (unsigned j = 1; j < passes; ++j)
                for (unsigned k = 0; k < 3; ++k)
                    if (std::abs(uv[axis] * (1u << k) - uv[2*j + axis]) > 1e-5f)
                        scales[j][axis] &= ~(1u << k);
        }
    }
    for (unsigned j = 1; j < passes; ++j)
        if (!scales[j][0] || !scales[j][1])
            return (high[0]-low[0])*w <= 512 && (high[1]-low[1])*h <= 512 ? small : large;
    return shared;
}
}
#endif
