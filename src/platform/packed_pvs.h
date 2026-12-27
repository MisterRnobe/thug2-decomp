#pragma once
#include "bvh_probe.h"
#include "cube_visibility.h"

namespace island::packed_pvs {
inline constexpr unsigned mode=14;
struct Metrics { unsigned passes, misses, bytes, groups; };
inline Metrics metrics{};

// Cache keys are the remapped cube row and immutable heading mask. Keep
// movers independent of the cache so newly moving meshes are always visited.
struct Group { bvh::Packet box; uint16_t index[4]; };
struct Entry {
    int row=-2;
    const yaw_pvs::Bits* direction=nullptr;
    yaw_pvs::Bits fallback{};
    std::vector<Group> groups;
    void compile(int cell,const yaw_pvs::Bits* yaw){
        row=cell;
        direction=yaw;
        fallback.fill(0);
        groups.clear();
        unsigned lane=0;
        for(unsigned w=0;w<fallback.size();++w){
            unsigned bits=~((row>=0?cube::rows[row].mask[w]:0u)|(yaw?(*yaw)[w]:0u));
            if(w+1==fallback.size())bits&=(1u<<26)-1; // NO has 2938 meshes
            while(bits){
                unsigned i=w*32+std::countr_zero(bits);
                bits&=bits-1;
                const auto& b=box_probe::boxes[i];
                if(b.lo[0]>b.hi[0]){
                    fallback[w]|=1u<<(i%32);
                    continue;
                }
                if(!lane)groups.emplace_back();
                auto& g=groups.back();
                g.index[lane]=i;
                g.box.valid|=1u<<lane;
                for(unsigned k=0;k<3;k++){
                    g.box.axis[k][0][lane]=b.lo[k];
                    g.box.axis[k][1][lane]=b.hi[k];
                }
                lane=(lane+1)%4;
            }
        }
    }
    template<class Candidates>
    void filter(const box_probe::Frustum& fr,Candidates& c)const{
        for(unsigned w=0;w<fallback.size();++w)c.words[w]=fallback[w]|c.movers[w];
        for(auto& g:groups){
            auto drop=g.box.outside(fr);
            bvh::stats.culled+=std::popcount(drop);
            for(unsigned live=g.box.valid&~drop;live;live&=live-1)
                c.mark(g.index[std::countr_zero(live)]);
        }
        bvh::stats.packets+=groups.size();
    }
};
struct Cache {
    std::array<Entry,128> slots;
    unsigned next=0,lastMiss=0;
    template<class Camera,class Candidates>
    void apply(const Camera& camera,const box_probe::Frustum& fr,Candidates& c){
        ++metrics.passes;
        ++cube::attempts;
        int cell=cube::lookup(camera.position);
        yaw_pvs::row=cell;
        const auto* yaw=yaw_pvs::lookup(camera);
        cube::hits+=cell>=0;
        soc::frames+=yaw!=nullptr;
        Entry* entry=nullptr;
        for(auto& slot:slots)
            if(slot.row==cell && slot.direction==yaw){entry=&slot;break;}
        if(!entry){
            ++metrics.misses;
            entry=&slots[next++%slots.size()];
            entry->compile(cell,yaw);
        }
        if(!metrics.bytes || metrics.misses!=lastMiss){
            lastMiss=metrics.misses;
            metrics.bytes=sizeof(Cache);
            for(auto& slot:slots)metrics.bytes+=slot.groups.capacity()*sizeof(Group);
        }
        metrics.groups+=entry->groups.size();
        entry->filter(fr,c);
    }
};
}
