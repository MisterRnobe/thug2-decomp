#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

namespace render::mobile::world_atlas {
inline constexpr int side = 1024, pad = 2;
struct Rect { int x{}, y{}; };
struct Layout {
    struct Row { int x, y, height; };
    int bottom{};
    std::vector<Row> rows;
    bool place(int w, int h, Rect& rect) {
        if (w<=0 || h<=0 || w>side-2*pad || h>side-2*pad) return false;
        w += 2*pad;
        h += 2*pad;
        for (auto& row : rows) {
            if (row.height<h || row.x+w>side) continue;
            rect = {row.x+pad,row.y+pad};
            row.x += w;
            return true;
        }
        if (bottom+h>side) return false;
        rows.push_back({w,bottom,h});
        rect = {pad,bottom+pad};
        bottom += h;
        return true;
    }
};
// Linear filtering needs the neighbouring texel on either side of the
// mapping. Leave a second guard texel for mediump interpolation.
inline int border(int v, int size, bool repeat) {
    return repeat ? (v%size+size)%size : std::clamp(v,0,size-1);
}
inline bool origin(float lo, float hi, int size, bool repeat, float& offset) {
    if (!std::isfinite(lo) || !std::isfinite(hi) || size<=0 || lo>hi) return false;
    offset = repeat ? std::floor(lo + .5f/size) : 0.f;
    return lo-offset>=-.5f/size && hi-offset<=1.f+.5f/size;
}
// Bake whole periods so a triangle crossing a seam still interpolates
// linearly. Clamp axes must stay inside the original one-tile footprint.
inline int periods(float lo,float hi,int size,bool repeat,float& offset) {
    if (origin(lo,hi,size,repeat,offset)) return 1;
    if (!repeat || size<=0 || !std::isfinite(lo) || !std::isfinite(hi) || lo>hi) return 0;
    const float limit=hi-offset-.5f/size;
    if (lo-offset<-.5f/size || limit<=1 || limit>4) return 0;
    return int(std::ceil(limit));
}
#ifdef IPAD_WORLD_ATLAS
inline bool enabled{};
inline struct Counts {
    unsigned candidates{}, mapped{}, draws{}, packedDraws{}, binds{};
} counts;
#endif
}
