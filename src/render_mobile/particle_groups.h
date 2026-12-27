#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace render::mobile_particles {

// Each source has one reference tile and seven frames of a small cluster.
// Texel-centre UVs prevent linear filtering from bleeding into other clips.
struct GroupClip {
    unsigned slot{}, height{};
    explicit operator bool() const { return height != 0; }

    void map(float& u, float& v, unsigned frame) const
    {
        u = ((slot%8)*128 + frame*16 + .5f + 15*u)/1024.f;
        v = ((slot/8)*16 + .5f + 15*v)/height;
    }
};

// Read both XYZ/colour and XYZ/colour/UV streams without alignment assumptions.
struct GroupPoint {
    float x,y,z;
    uint32_t colour;
};
static_assert(sizeof(GroupPoint)==16);

inline GroupPoint groupPoint(const uint8_t* src)
{
    GroupPoint p;
    std::memcpy(&p,src,sizeof p);
    return p;
}

inline float distanceSquared(GroupPoint a, GroupPoint b)
{
    const float x=a.x-b.x, y=a.y-b.y, z=a.z-b.z;
    return x*x+y*y+z*z;
}

// Only collapse overlapping geometry in the same submission. Compare all
// corners of every segment so distant tails cannot be pulled together.
inline bool compatible(const uint8_t* a, const uint8_t* b, unsigned stride, unsigned segments, bool sprites)
{
    for (unsigned s=0; s<segments; ++s,a+=4*stride,b+=4*stride) {
        const auto p = groupPoint(a);
        float extent = distanceSquared(p,groupPoint(a+stride));
        if (sprites) extent = std::min(extent,distanceSquared(p,groupPoint(a+3*stride)));
        if (!(extent>0)) return false;
        for (unsigned k=0; k<4; ++k) {
            const auto* va = a+k*stride;
            const auto* vb = b+k*stride;
            auto pa = groupPoint(va), pb = groupPoint(vb);
            if (!(distanceSquared(pa,pb) <= extent*(sprites ? .56f : .16f))) return false;
            if (((pa.colour^pb.colour)&0xc0c0c0c0u)!=0) return false;
            if (stride==24 && std::memcmp(va+16,vb+16,8)!=0) return false;
        }
    }
    return true;
}

struct GroupBatch {
    std::vector<uint8_t> data;
    std::vector<uint8_t> members;

    // The original buffer stays intact if a GLES material needs the general renderer.
    unsigned build(const uint8_t* input, unsigned quads, unsigned stride, unsigned segments,
                   GroupClip clip, unsigned clock, bool remapEffect)
    {
        if (!segments || quads<2*uint64_t(segments) || quads>16384 || quads%segments ||
            (stride!=16 && stride!=24) || (clip && (stride!=24 || segments!=1)) ||
            (remapEffect && !clip)) return 0;
        const unsigned bytes = stride*4*segments;
        const unsigned count = quads/segments;
        data.clear();
        members.clear();
        data.reserve(count*bytes);
        members.reserve(count);
        for (unsigned i=0; i<count; ++i) {
            const auto* src = input+i*bytes;
            // Each particle in the previous flipbook has its own UV phase.
            std::array<uint8_t,96> canonical;
            if (remapEffect) {
                std::memcpy(canonical.data(),src,96);
                constexpr float uv[][2]{{0,0},{1,0},{1,1},{0,1}};
                for (unsigned j=0; j<4; ++j)
                    std::memcpy(canonical.data()+24*j+16,uv[j],8);
                src=canonical.data();
            }
            const unsigned last = members.size();
            unsigned j=last;
            // Keep the search local to preserve translucent draw order.
            for (unsigned offset=1; offset<=std::min(last,8u); ++offset) {
                const unsigned candidate = last-offset;
                if (members[candidate]<4 &&
                    compatible(data.data()+candidate*bytes,src,stride,segments,bool(clip))) {
                    j=candidate;
                    break;
                }
            }
            if (j==last) {
                data.insert(data.end(),src,src+bytes);
                members.push_back(1);
                continue;
            }
            const float weight = 1.f/++members[j];
            for (unsigned k=0; k<4*segments; ++k) {
                auto* dst = data.data()+j*bytes+k*stride;
                auto a=groupPoint(dst), b=groupPoint(src+k*stride);
                a.x+=(b.x-a.x)*weight;
                a.y+=(b.y-a.y)*weight;
                a.z+=(b.z-a.z)*weight;
                std::memcpy(dst,&a,sizeof a);
            }
        }
        if (members.size()==count) return 0;
        for (unsigned i=0; i<members.size(); ++i) {
            auto* dst = data.data()+i*bytes;
            const auto p = groupPoint(dst), q = groupPoint(dst+2*stride);
            const unsigned frame = members[i]==1 ? 0 : 1+((clock/80+i*3)%7);
            const float grow = members[i]==1 ? 0.f : members[i]==2 ? .25f : .38f;
            for (unsigned k=0; k<4*segments; ++k) {
                auto* v = dst+k*stride;
                auto point = groupPoint(v);
                if (clip) {
                    point.x += grow*(point.x-(p.x+q.x)*.5f);
                    point.y += grow*(point.y-(p.y+q.y)*.5f);
                    point.z += grow*(point.z-(p.z+q.z)*.5f);
                    float uv[2];
                    std::memcpy(uv,v+16,8);
                    clip.map(uv[0],uv[1],frame);
                    std::memcpy(v+16,uv,8);
                }
                const unsigned alpha = point.colour>>24;
                const unsigned boost = clip ? alpha*(members[i]-1)/3 : alpha*(members[i]-1);
                point.colour = (point.colour&0xffffffu) | (std::min(255u,alpha+boost)<<24);
                std::memcpy(v,&point,sizeof point);
            }
        }
        return members.size()*segments;
    }
};
}
