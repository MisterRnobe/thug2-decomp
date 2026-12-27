#pragma once
#include "geometry.h"
#include <cstring>

namespace render::mobile {
// Bind-pose records from the game's CPU skin stream. Read with memcpy because
// the original records are byte addressed. Only layered materials need the extra UV sets.
struct SkinSource {
    float position[3], normal[3];
    uint32_t bgra;
    float uv[8];
    uint8_t bones[4];
    float weights[3];
};
static_assert(sizeof(SkinSource) == 76);

struct LayerVertex {
    float position[3];
    uint32_t bgra;
    float uv[8];
};
static_assert(sizeof(LayerVertex) == 48);

// A matrix supplies contiguous row-major floats. The affine case dominates;
// the homogeneous divide matches transform_coord for non-affine inputs.
template <class Matrix, class Output = Vertex, class Source = SkinSource>
bool skin(std::span<const uint8_t> bytes, unsigned influences, std::span<Matrix> palette, std::span<Output> output)
{
    if (influences < 1 || influences > 3 || bytes.size() / sizeof(Source) < output.size())
        return false;
    for (auto& dst : output) {
        Source v;
        std::memcpy(&v, bytes.data(), sizeof v);
        bytes = bytes.subspan(sizeof v);
        dst.bgra = v.bgra;
        static_assert(sizeof(dst.uv) <= sizeof(v.uv));
        std::memcpy(dst.uv, v.uv, sizeof(dst.uv));
        const unsigned n = v.weights[0] == 1.f ? 1 : influences;
        for (unsigned j = 0; j < n; ++j) {
            if (j == 2 && !v.weights[2])
                continue;
            if (v.bones[j] >= palette.size())
                return false;
            const auto* m = palette[v.bones[j]].data();
            auto component = [&](unsigned k) {
                return (v.position[0] * m[k] + v.position[1] * m[4 + k]) + (v.position[2] * m[8 + k] + m[12 + k]);
            };
            const float w = component(3);
            if (!w)
                return false;
            const float weight = (n == 1 ? 1.f : v.weights[j]) / w;
            for (unsigned k = 0; k < 3; ++k)
                dst.position[k] = (j ? dst.position[k] : 0.f) + weight * component(k);
        }
    }
    return true;
}
} // namespace render::mobile
