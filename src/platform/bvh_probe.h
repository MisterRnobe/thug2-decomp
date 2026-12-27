#pragma once
#include "aabb_probe.h"
#include <algorithm>
#include <bit>
#include <cstdint>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

namespace island::bvh {
using box_probe::Box; using box_probe::Frustum; using box_probe::boxes;
inline bool active=false;
inline constexpr unsigned flatNeon=6; // bit 2 bypasses traversal, bit 1 enables NEON
inline unsigned mode=0;
inline unsigned flatPasses=0;
inline void selectAll(std::vector<uint32_t>& words,unsigned count){
    std::fill(words.begin(),words.end(),~uint32_t{0});
    if(unsigned tail=count%32)words.back()=(uint32_t{1}<<tail)-1;
}
struct Counters { unsigned nodes, skipped, packets, culled; };
inline Counters stats{};

// Only static meshes with known boxes participate. Invalid lanes are masked.
struct Packet {
    float axis[3][2][4]{};
    unsigned valid{};
    unsigned outside(const Frustum& fr) const {
#if defined(__ARM_NEON)
        auto out=vdupq_n_u32(0);
        for(const auto& p:fr.planes){
            auto d=vmulq_n_f32(vld1q_f32(axis[0][p.x]),p.a);
            d=vmlaq_n_f32(d,vld1q_f32(axis[1][p.y]),p.b);
            d=vmlaq_n_f32(d,vld1q_f32(axis[2][p.z]),p.c);
            out=vorrq_u32(out,vcgtq_f32(vaddq_f32(d,vdupq_n_f32(p.d)),vdupq_n_f32(.1f)));
        }
        const unsigned weights[4]={1,2,4,8};
        auto bits=vandq_u32(out,vld1q_u32(weights));
        auto pair=vorr_u32(vget_low_u32(bits),vget_high_u32(bits));
        return valid & (vget_lane_u32(pair,0)|vget_lane_u32(pair,1));
#else
        return 0;
#endif
    }
};
struct Cache {
    std::vector<Box> nodes;
    std::vector<Packet> packets;
    template<class Tree,class Bounds> void build(const Tree& tree,const Bounds& bounds){
        nodes.clear();
        tree.each_group([&](auto ids){
            Box result{{INFINITY,INFINITY,INFINITY},{-INFINITY,-INFINITY,-INFINITY}};
            for(unsigned i:ids){
                auto& b=boxes[i];
                auto& s=bounds[i];
                bool known=b.lo[0]<=b.hi[0];
                for(int k=0;k<3;++k){
                    result.lo[k]=std::min(result.lo[k],known?b.lo[k]:s.centre[k]-s.radius);
                    result.hi[k]=std::max(result.hi[k],known?b.hi[k]:s.centre[k]+s.radius);
                }
            }
            nodes.push_back(result);
        });
        packets.assign((boxes.size()+3)/4,Packet{});
        for(unsigned i=0;i<boxes.size();++i){
            auto& box=boxes[i];
            if(box.lo[0]>box.hi[0])continue;
            auto& p=packets[i/4];
            p.valid|=1u<<(i%4);
            for(unsigned k=0;k<3;k++){
                p.axis[k][0][i%4]=box.lo[k];
                p.axis[k][1][i%4]=box.hi[k];
            }
        }
    }
    template<class Candidates,class Mask>
    void filter(const Frustum& fr,Candidates& c,Mask& mask)const{
        for(unsigned w=0;w<c.words.size();++w){
            unsigned bits=c.words[w]&~c.movers[w], drop=0;
            while(bits){
                unsigned shift=std::countr_zero(bits)&~3u;
                const auto& p=packets[w*8+shift/4];
                if((bits>>shift)&p.valid){
                    ++stats.packets;
                    drop|=(p.outside(fr)<<shift)&bits;
                }
                bits&=~(15u<<shift);
            }
            c.words[w]&=~drop;
            while(drop){
                mask[w*32+std::countr_zero(drop)]=0;
                ++stats.culled;
                drop&=drop-1;
            }
        }
    }
};
}
