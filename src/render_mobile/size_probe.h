#pragma once
#include "geometry.h"
#include "base/maths/matrix_neon.h"
#include <algorithm>
#include <cmath>

namespace render::mobile::size_probe {
struct Box {
    float lo[3]{}, hi[3]{};
    bool valid{};
    explicit Box(std::span<const Vertex> vertices) {
        for (const auto& v : vertices) {
            for (int i=0; i<3; ++i) {
                const float x = v.position[i];
                if (!std::isfinite(x)) { valid = false; return; }
                lo[i] = valid ? std::min(lo[i],x) : x;
                hi[i] = valid ? std::max(hi[i],x) : x;
            }
            valid = true;
        }
    }
};
struct Projection {
    float clip[16];
    float width, height;
    void begin(const View& v) {
        maths::multiply_neon(clip,v.view.data(),v.projection.data());
        maths::multiply_neon(clip,v.world.data(),clip);
        width = v.width * .5f;
        height = v.height * .5f;
    }
    // With positive W, projected extrema lie at corners. Keep the full
    // extent even at the edge of the viewport to avoid partial-object bias.
    float pixels(const Box& box) const {
        if (!box.valid || !width || !height) return INFINITY;
        float left=INFINITY, right=-INFINITY, bottom=INFINITY, top=-INFINITY;
        for (int i=0; i<8; ++i) {
            float x=i&1 ? box.hi[0] : box.lo[0], y=i&2 ? box.hi[1] : box.lo[1],
                  z=i&4 ? box.hi[2] : box.lo[2];
            auto dot = [&](int j) { return x*clip[j]+y*clip[4+j]+z*clip[8+j]+clip[12+j]; };
            const float w=dot(3);
            if (!(w>0) || !std::isfinite(w)) return INFINITY;
            const float u=dot(0)/w, v=dot(1)/w;
            if (!std::isfinite(u) || !std::isfinite(v)) return INFINITY;
            left=std::min(left,u); right=std::max(right,u);
            bottom=std::min(bottom,v); top=std::max(top,v);
        }
        return std::max(width*(right-left),height*(top-bottom));
    }
};
struct Counts { unsigned meshes{}, triangles{}, calls{}; };
struct Frame {
    Counts total, below[5];
    void add(float size, unsigned triangles, bool draw) {
        auto count = [&](Counts& c) {
            if (draw) ++c.calls;
            else { ++c.meshes; c.triangles+=triangles; }
        };
        count(total);
        for (unsigned i=0; i<5; ++i)
            if (size < (2u<<i)) count(below[i]);
    }
};
inline Frame current;
}
