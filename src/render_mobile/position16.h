#pragma once
#include "geometry.h"
#include <cmath>
#include <cstddef>

namespace render::mobile::position16 {
// 21 fixed-point bits per coordinate. Negative W carries three 5-bit cells.
// Ordinary three-component float attributes have implicit W=1 in GLES.
struct Packed {
    int16_t xyz[3], cell;
    uint32_t bgra;
    float uv[2];
};
static_assert(sizeof(Packed)==20 && offsetof(Packed,bgra)==8 && offsetof(Packed,uv)==12);

inline bool encode(const Vertex& v, Packed& p)
{
    unsigned cells = 0;
    for (unsigned i=0;i<3;++i) {
        const float q = std::round(v.position[i]*16.f);
        if (!(q >= -1048576.f && q < 1048576.f)) return false;
        const unsigned biased = unsigned(int(q)+1048576);
        p.xyz[i] = int16_t(int(biased & 65535)-32768);
        cells |= (biased >> 16) << (5*i);
    }
    p.cell = int16_t(-1-int(cells));
    p.bgra = v.bgra;
    p.uv[0] = v.uv[0];
    p.uv[1] = v.uv[1];
    return true;
}
inline float error2(const Vertex& v, const Packed& p)
{
    float sum = 0;
    const unsigned cells = unsigned(-1-int(p.cell));
    for (unsigned i=0;i<3;++i) {
        const float cell = float((cells>>(5*i)) & 31);
        const float diff = p.xyz[i]/16.f + (cell-15.5f)*4096.f - v.position[i];
        sum += diff*diff;
    }
    return sum;
}
inline unsigned uploads{}, draws{}, vertices{}, rejected{};
inline float worst2{};
}
