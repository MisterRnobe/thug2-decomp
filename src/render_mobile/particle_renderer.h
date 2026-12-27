#pragma once
#include "render_mobile/mobile_particles.h"
#include "render_mobile/mobile_range.h"
#include <algorithm>
#include <cstring>

namespace render::mobile_particles {
static inline bool useMobileRenderer()
{
#ifdef IPAD_WATER_LAYERS
    if (waterPass != WaterPass::mobile) return false;
#endif
#ifdef IPAD_WATER_SNAPSHOT
    // Snapshot playback needs the original named material submissions.
    return false;
#else
    return mode == Mode::limited;
#endif
}

using Point = std::array<float, 3>;
constexpr uint32_t blendName = 0x54628ed7u;

bool outsideBuffer(const Point& eye, GpuVertexBuffer* buffer, unsigned first, unsigned stride, unsigned count);

// Conservative rejection for flexible streams including history trails.
// Test actual world vertices, not the current emitter's position.
inline bool outsideStream(const Point& eye, const uint8_t* data, unsigned stride, unsigned count)
{
    if (!mobile_range::metres || !count) return false;
    const float limit = mobile_range::metres * (100.f / 2.54f);
    unsigned common = 63;
    for (unsigned i=0; i<count && common; ++i) {
        Point v;
        std::memcpy(v.data(), data + i*stride, sizeof(float)*3);
        unsigned mask = 0;
        for (unsigned k=0; k<3; ++k) {
            const float d = v[k] - eye[k];
            if (d > limit) mask |= 1u << (2*k);
            if (d < -limit) mask |= 2u << (2*k);
        }
        common &= mask;
    }
    return common != 0;
}

// Keep the engine's burst clock, colour interpolation and four RNG steps.
// Generate the visible quad directly in the native 24-byte GLES vertex layout.
struct BillboardBatch {
    Point eye, backward, right, up;
    uint32_t blend;
    bool water;

    template<class Vertex, class Curve>
    bool write(Vertex* out, const Curve& path, const Curve& spread, float age,
               const std::array<float,4>& random, uint32_t colour, float radiusScale = 1.f, float maxRatio = 0.f) const
    {
        const unsigned alpha = colour >> 24;
        // Fixed-alpha materials can be bright even with a zero vertex alpha.
        if (blend == blendName && alpha <= 1) return false;
        auto sample = [age](float a,float b,float c) { return a + age*(b + age*c); };
        auto axis = [&](float a,float b,float c,float sa,float sb,float sc,float r) {
            return sample(a,b,c) + r*sample(sa,sb,sc);
        };
        const float x = axis(path.a.x,path.b.x,path.c.x,spread.a.x,spread.b.x,spread.c.x,random[0]);
        const float y = axis(path.a.y,path.b.y,path.c.y,spread.a.y,spread.b.y,spread.c.y,random[1]);
        const float z = axis(path.a.z,path.b.z,path.c.z,spread.a.z,spread.b.z,spread.c.z,random[2]);
        float size = radiusScale * axis(path.a.w,path.b.w,path.c.w,spread.a.w,spread.b.w,spread.c.w,random[3]);
        const float depth = (eye[0]-x)*backward[0] + (eye[1]-y)*backward[1] + (eye[2]-z)*backward[2];
        if (depth <= 0 || !size) return false;
        // Bound very faint mist by projected size, including distant, huge quads.
        if (blend == blendName && alpha < 8) {
            const float cap = depth * (0.08f * alpha);
            size = std::clamp(size,-cap,cap);
        }
        if (maxRatio>0) size=std::clamp(size,-depth*maxRatio,depth*maxRatio);
        size *= scale(eye,x,y,z,size,size,water);
        if (!size) return false;
        auto corner = [&](float sx,float sy,float u,float v) {
            auto delta = [&](int k) { return size * (sx*right[k]+sy*up[k]); };
            return Vertex{x+delta(0),y+delta(1),z+delta(2),colour,u,v};
        };
        out[0] = corner(-1, 1,0,0);
        out[1] = corner( 1, 1,1,0);
        out[2] = corner( 1,-1,1,1);
        out[3] = corner(-1,-1,0,1);
        return true;
    }

    // Sample the centreline at three heights, independently of burst density.
    template<class Vertex, class Curve>
    unsigned fire(Vertex* out, const Curve& path, const Curve& spread, float start, float end,
                  float life, uint32_t clock, uint32_t label) const
    {
        if (start >= end || life <= 0) return 0;
        constexpr EffectClip plume{0,8,24};
        unsigned n = 0;
        for (unsigned i=0; i<3; ++i) {
            const float t = (i+.5f)/3.f;
            const float age = start+(end-start)*(.045f+.48f*t);
            const float strength = std::min(1.f,(end-start)*4/life)*(1.f-t)*(1.f-start/life);
            const unsigned alpha = unsigned(255.f*std::clamp(strength*1.65f,0.f,1.f));
            if (!alpha) continue;
            Vertex* quad = out+4*n;
            if (!write(quad,path,spread,age,{1.5f,1.5f,1.5f,1.85f},(alpha<<24)|0xffffffu,1.35f)) continue;
            plume.map(quad,(clock%2000)*.001f,label*2654435761u+i*0x50000000u);
            ++n;
        }
        return n;
    }

    // Approximate a continuous emitter with bounded animated slices along
    // its original curve. Samples are stable when the oldest burst expires.
    template<class Vertex, class Curve, class Shades>
    unsigned plume(Vertex* out, const PlumeRule& rule, const Curve& path, const Curve& spread,
                   float start, float end, float life, uint32_t clock, const Shades& shades,
                   float colourMid, unsigned population) const
    {
        if (life<=0 || start>=end || !population || !rule.layers || !rule.clip) return 0;
        const unsigned count=std::min(rule.layers,population);
        const float density=std::min(5.f,float(population)/count);
        const bool spray=rule.layers==12;
        unsigned written=0;
        for (unsigned i=0;i<count;++i) {
            const float age=start+(end-start)*((i+.5f)/count);
            float f=age/life;
            unsigned from=0,to=2;
            if (colourMid>0 && colourMid<1) {
                if (f<colourMid) { to=1; f/=colourMid; }
                else { from=1; f=(f-colourMid)/(1-colourMid); }
            }
            auto channel=[&](unsigned c,float gain) {
                const float value=(1-f)*shades[from][c]+f*shades[to][c];
                return uint32_t(std::clamp(value*gain+.5f,0.f,255.f));
            };
            const auto alpha=channel(3,density);
            const uint32_t colour=(alpha<<24)|(channel(0,1)<<16)|(channel(1,1)<<8)|channel(2,1);
            // Stratify the emitter box in three different orders. Keep the
            // size at the authored mean, enlarged for the tile's soft border.
            const uint32_t seed=rule.label*2654435761u+i*0x9e3779b9u;
            auto sample=[&](unsigned shift) { return 1.5f+(int((seed>>shift)&255)-127.5f)/300.f; };
            Vertex* quad=out+4*written;
            if (!write(quad,path,spread,age,{sample(0),sample(8),sample(16),1.5f},
                       colour,spray ? 2.2f : 1.55f)) continue;
            rule.clip.map(quad,(clock%16000)*.001f,seed);
            ++written;
        }
        return written;
    }

    template<class Vertex, class Curve, class Shades>
    unsigned cluster(Vertex* out, Cluster kind, const Curve& path, const Curve& spread,
                     float start, float end, float life, uint32_t clock, uint32_t label,
                     const Shades& shades) const
    {
        if (kind == Cluster::barrel) return fire(out,path,spread,start,end,life,clock,label);
        if (start >= end || life <= 0) return 0;
        const bool vent = kind == Cluster::vent;
        const bool splash = kind == Cluster::splash;
        const bool steam = kind == Cluster::steam || vent || splash;
        const bool smoke = kind == Cluster::smoke;
        const bool pit = kind == Cluster::pit;
        const EffectClip clip = steam ? EffectClip{0,10,12} : smoke ? EffectClip{0,9,8} : EffectClip{0,8,24};
        unsigned count = layerCount(kind);
        float maxRatio = 0;
#ifdef IPAD_MIST_COMPARE
        if (vent && ventTest==VentTest::single) count=1;
        if (vent && ventTest==VentTest::cap) maxRatio=.16f;
#endif
        const float fill = std::min(1.f,(end-start)*4/life);
        unsigned n = 0;
        for (unsigned i=0; i<count; ++i) {
            const float t = (i+.5f)/count;
            // Cover the long fire trench along Z, and stratify smoke across the emitter box.
            const float f = pit ? .23f+.14f*(i%2) : smoke || steam ? t : .12f+.55f*t;
            const float age = start+(end-start)*f;
            const float a = age/life;
            std::array<float,4> sample{1.5f,1.5f,1.5f,1.5f};
            float size = pit ? 1.94f : 2.1f;
            uint32_t colour;
            if (vent || splash) {
                // Compact steam column or the low spray at the landing point.
                const auto& shade = shades[vent ? 1 : 0];
                const float weight = fill*(1.f-a)*(vent ? (count==1 ? 4.5f : 1.8f) : 1.3f);
                const auto alpha = unsigned(std::clamp(shade[3]*weight,0.f,255.f));
                colour = (alpha<<24)|(uint32_t(shade[0])<<16)|(uint32_t(shade[1])<<8)|shade[2];
                sample[0] += (int(i%3)-1)*.14f;
                sample[2] += (int(i%2)*2-1)*.12f;
                size = vent ? .93f : .65f;
                if (count==1) {
                    sample[0]=sample[2]=1.5f;
                    size=1.1f;
                }
            } else if (steam || smoke) {
                const float weight = steam ? 1.f-std::abs(2*a-1) : 1.f-a;
                const auto& shade = shades[steam ? 1 : 0];
                const float opacity = shade[3]*weight*fill*(steam ? 3.f : 4.f);
                colour = (unsigned(std::min(255.f,opacity))<<24) | (uint32_t(shade[0])<<16) |
                         (uint32_t(shade[1])<<8) | shade[2];
                sample[0] += (int(i*7%11)-5)*.064f;
                sample[1] += (int(i*3%7)-3)*.08f;
                sample[2] += (int(i*5%13)-6)*.07f;
                size = steam ? 1.55f : 1.6f;
            } else {
                if (pit) {
                    sample[2] = 1.f+t;
                    sample[0] += (int(i*7%11)-5)*.064f;
                }
                const float opacity = fill*(1.f-a)*(pit ? .53f : .95f);
                colour = (unsigned(255*std::min(1.f,opacity))<<24) | 0xff8928u;
            }
            Vertex* quad = out+4*n;
            if (!write(quad,path,spread,age,sample,colour,size,maxRatio)) continue;
            clip.map(quad,(clock%4000)*.001f,label*2654435761u+i*0x90000000u);
            ++n;
        }
        return n;
    }
};
}
