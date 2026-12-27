#pragma once
#ifdef IPAD_FACADES
#include "platform/facade.h"
#include "platform/relief_runtime.h"
#include "platform/isolate.h"
#include <fstream>
#include <SDL3/SDL.h>
#endif
#include <array>
#include <map>
#include <vector>
#include <cstdint>
#include <algorithm>
namespace island::boxes {
using Point=std::array<float,3>;
struct Bounds { Point lo,hi; };
inline std::map<unsigned,Bounds> sectors;
inline std::vector<Point> vertices;
inline std::vector<uint16_t> indices;
#ifdef IPAD_FACADES
inline bool textured, hazeTest, haze;
inline unsigned side;
inline std::map<unsigned,facade::Sector> atlas;
inline std::vector<uint8_t> pixels;
inline std::vector<std::array<float,2>> coords;
inline bool load() {
    if(side) return true;
    const auto* base=SDL_GetBasePath();
    if(!base) return false;
    std::ifstream in(std::string(base)+"BO.facade",std::ios::binary);
    facade::Header h{};
    if(!in.read(reinterpret_cast<char*>(&h),sizeof h)||h.magic!=facade::magic||
       !h.count||h.count>3973||(h.side!=1024 && h.side!=2048))return false;
    atlas.clear();
    for(unsigned i=0;i<h.count;i++){
        facade::Sector s{};
        if(!in.read(reinterpret_cast<char*>(&s),sizeof s))return false;
        for(auto t:s.face)
            if(!t.w||!t.h||t.x+t.w>h.side||t.y+t.h>h.side)return false;
        if(!atlas.emplace(s.id,s).second)return false;
    }
    hazeTest=bool(std::ifstream(std::string(base)+"BO.haze"));
    if(hazeTest) SDL_Log("facades haze 52 145 48");
    if(!relief::load(base,h.side) || (relief::enabled && !hazeTest))return false;
    // QEM and short-edge LOD share the relief atlas. Leave the unused
    // 16 MiB box projection on disk for this comparison.
    if(!relief::qem){
        pixels.resize(h.side*h.side*4);
        if(!in.read(reinterpret_cast<char*>(pixels.data()),pixels.size())||in.peek()!=EOF)return false;
    }
    side=h.side;
    SDL_Log("facades loaded %u %u",side,h.count);
    return true;
}
#endif
inline bool active;
inline unsigned calls;
inline int capture=-1;

// Aggregate only the distant, visible part of each sector. Never expand a
// proxy with nearby pieces which are still being drawn by the game.
inline void add(unsigned sector,Point lo,Point hi) {
    auto& box=sectors.try_emplace(sector,Bounds{lo,hi}).first->second;
    for(int k=0;k<3;k++){
        box.lo[k]=std::min(box.lo[k],lo[k]);
        box.hi[k]=std::max(box.hi[k],hi[k]);
    }
}
inline void build() {
    vertices.clear();
    indices.clear();
    constexpr unsigned faces[][4]={{0,1,3,2},{4,6,7,5},{0,4,5,1},{2,3,7,6},{0,2,6,4},{1,5,7,3}};
#ifdef IPAD_FACADES
    coords.clear();
    if(!load()){++errors;return;}
    for(auto& [id,b]:sectors){
        const auto found=atlas.find(id);
        if(found==atlas.end()){++errors;return;}
        const auto& s=found->second;
        for(unsigned f=0;f<6;f++){
            const unsigned base=vertices.size();
            if(base+4>65536){++errors;return;}
            auto tile=s.face[f];
            for(unsigned j:faces[f]){
                Point p{};
                for(int k=0;k<3;k++)
                    p[k]=(j&(1u<<k)) ? std::max(b.hi[k],b.lo[k]+1.f) : b.lo[k];
                vertices.push_back(p);
                auto uv=[&](unsigned axis,unsigned start,unsigned n){
                    float ratio=(p[axis]-s.lo[axis])/std::max(s.hi[axis]-s.lo[axis],.001f);
                    return (start+std::clamp(ratio,0.f,1.f)*n)/side;
                };
                coords.push_back({uv(facade::axes[f/2][0],tile.x,tile.w),
                                  uv(facade::axes[f/2][1],tile.y,tile.h)});
            }
            for(unsigned j:{0,1,2,0,2,3})indices.push_back(uint16_t(base+j));
        }
    }
#else
    for(auto [id,b]:sectors){
        unsigned base=vertices.size();
        for(unsigned j=0;j<8;j++){
            Point p{};
            for(int k=0;k<3;k++)
                p[k]=(j&(1u<<k)) ? std::max(b.hi[k],b.lo[k]+1.f) : b.lo[k];
            vertices.push_back(p);
        }
        for(auto& f:faces)
            for(unsigned j:{0,1,2,0,2,3}) indices.push_back(uint16_t(base+f[j]));
    }
#endif
}
}
namespace render::mobile { void draw_far_boxes(); }
