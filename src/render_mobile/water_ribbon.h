#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace render::mobile_particles {
// One strip per live burst, sampled in age space so opening and shutting a
// valve only draws the portion reached by the water. Frame 32 selects the
// original sprite with mirrored V. Frames 0..31 sample the baked spray.
inline constexpr int waterSegments = 12;

inline unsigned sprayFrame(uint32_t timeMs, uint32_t label)
{
    return ((timeMs % 1000u + label % 1000u) % 1000u) * 32u / 1000u;
}

template<class Vertex, class Curve>
void waterRibbon(Vertex* out, const Curve& path, const Curve& spread,
                 const std::array<float,3>& right, const std::array<float,3>& up,
                 float start, float end, float lifetime, float phase, uint32_t rgb, unsigned frame = 32, float widthScale = 1.f)
{
    auto centre = [](const auto& p, const auto& s) {
        return std::array<float,4>{p.x+1.5f*s.x,p.y+1.5f*s.y,p.z+1.5f*s.z,p.w+1.5f*s.w};
    };
    const auto a=centre(path.a,spread.a), b=centre(path.b,spread.b), c=centre(path.c,spread.c);
    Vertex left{}, rightEdge{};
    for (int i=0; i<=waterSegments; ++i) {
        const float t=start+(end-start)*(float(i)/waterSegments);
        auto at=[&](int k) { return a[k]+t*(b[k]+t*c[k]); };
        float dx=0, dy=0;
        for (int k=0;k<3;++k) {
            const float tangent=b[k]+2*t*c[k];
            dx+=tangent*right[k];
            dy+=tangent*up[k];
        }
        // Perpendicular to the projected trajectory.
        const float len=std::sqrt(dx*dx+dy*dy);
        if (len>0.001f) { dx/=len; dy/=len; }
        else { dx=0; dy=1; }
        const float width=widthScale*std::clamp(at(3)*0.75f,5.f,32.f);
        auto offset=[&](int k) { return width*(dy*right[k]-dx*up[k]); };
        const float age=t/lifetime;
        const float wave=std::abs(std::fmod(2.f+age*6.f-phase,2.f)-1.f);
        // Half-texel inset plus a guard texel at each end for mediump UVs.
        const float v=frame<32 ? ((frame/16)*512.f+1.5f+509.f*age)/1024.f : 0.18f+0.64f*wave;
        const auto alpha=uint32_t(210.f*std::clamp((1.f-age)*5.f,0.f,1.f));
        const auto color=(alpha<<24)|(rgb&0xffffffu);
        auto point=[&](float side,float u) {
            if (frame<32) u=((frame%16)*64.f+1.5f+61.f*u)/1024.f;
            return Vertex{at(0)+side*offset(0),at(1)+side*offset(1),at(2)+side*offset(2),color,u,v};
        };
        const Vertex l=point(-1,0), r=point(1,1);
        if (i) {
            *out++=left; *out++=rightEdge; *out++=r; *out++=l;
        }
        left=l; rightEdge=r;
    }
}
}
