#pragma once
#include "platform/relief.h"
#include "platform/isolate.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <vector>

namespace island::relief {
inline bool enabled, selected;
inline std::map<unsigned,Mesh> meshes;
inline std::vector<Corner> pool;
inline std::vector<uint8_t> pixels;
inline std::vector<std::array<float,3>> positions;
inline std::vector<std::array<float,2>> uv;
inline std::vector<uint16_t> elements;
inline std::array<unsigned,3> used;
inline unsigned fallback;
inline bool qem;
inline std::map<unsigned,Mesh> alternate;
inline std::vector<Corner> alternatePool;
inline std::vector<Range> visible;

namespace resident {
inline bool enabled, active;
inline std::vector<Corner> pool;
inline std::vector<uint16_t> indices, frame;
inline unsigned revision;

inline bool load(const std::string& base,unsigned side){
    std::ifstream in(base+"BO.gpu",std::ios::binary);
    if(!in)return true;
    Header h{};
    if(!in.read((char*)&h,sizeof h)||h.tag!=0x314f4247||h.side!=side||
       !h.count||h.count>65536||h.vertices!=alternatePool.size())return false;
    pool.resize(h.count);
    indices.resize(h.vertices);
    if(!in.read((char*)pool.data(),sizeof(Corner)*pool.size())||
       !in.read((char*)indices.data(),sizeof(uint16_t)*indices.size())||in.peek()!=EOF)return false;
    for(size_t i=0;i<indices.size();i++){
        auto n=indices[i];
        if(n>=pool.size()||pool[n].xyz!=alternatePool[i].xyz||pool[n].uv!=alternatePool[i].uv)
            return false;
    }
    SDL_Log("resident loaded %u %u",h.count,h.vertices);
    enabled=true;
    return true;
}

inline void prepare(){
    frame.clear();
    for(auto r:visible)
        frame.insert(frame.end(),indices.begin()+r.first,indices.begin()+r.first+r.count);
    ++revision;
}
}

inline bool readGeometry(std::ifstream& in,unsigned side,std::map<unsigned,Mesh>& records,
                         std::vector<Corner>& corners){
    Header h{};
    if(!in.read((char*)&h,sizeof h)||h.tag!=magic||h.side!=side||
       !h.count||h.count>3973||!h.vertices||h.vertices>1000000)return false;
    records.clear();
    for(unsigned i=0;i<h.count;i++){
        Mesh m{};
        if(!in.read((char*)&m,sizeof m)||m.id>=3973||!records.emplace(m.id,m).second)return false;
        for(auto r:m.levels)
            if(r.first>h.vertices||!r.count||r.count%3||r.count>h.vertices-r.first)return false;
    }
    corners.resize(h.vertices);
    return bool(in.read((char*)corners.data(),sizeof(Corner)*corners.size()));
}
inline bool load(const std::string& base,unsigned side){
    std::ifstream in(base+"BO.relief",std::ios::binary);
    if(!in)return true;
    if(!readGeometry(in,side,meshes,pool))return false;
    pixels.resize(side*side*4);
    if(!in.read((char*)pixels.data(),pixels.size())||in.peek()!=EOF)return false;
    std::ifstream alt(base+"BO.qem",std::ios::binary);
    if(alt){
        if(!readGeometry(alt,side,alternate,alternatePool)||alt.peek()!=EOF||
           meshes.size()!=alternate.size())return false;
        for(auto& row:meshes)if(!alternate.count(row.first))return false;
        if(!resident::load(base,side))return false;
        qem=true;
        SDL_Log("qem loaded %u %u",unsigned(alternate.size()),unsigned(alternatePool.size()));
    }
    enabled=true;
    SDL_Log("relief loaded %u %u",unsigned(meshes.size()),unsigned(pool.size()));
    return true;
}
inline void begin(){
    visible.clear();
    positions.clear();uv.clear();elements.clear();used={};fallback=0;
}
// Once per frozen camera, outside the timed replay. All the actual
// simplification and UV generation happened on the host.
inline bool append(unsigned id,float distance){
    if(!enabled)return true;
    auto it=meshes.find(id);
    if(it==meshes.end()){++fallback;return false;}
    unsigned lod=distance<95.f ? 0 : distance<140.f ? 1 : 2;
    auto r=it->second.levels[lod];
    if(resident::enabled)r=alternate.at(id).levels[lod];
    if(positions.size()+r.count>65536){++errors;return false;}
    if(qem)visible.push_back(alternate.at(id).levels[lod]);
    ++used[lod];
    for(unsigned i=0;i<r.count;i++){
        auto& v=(resident::enabled?alternatePool:pool)[r.first+i];
        elements.push_back(uint16_t(positions.size()));
        positions.push_back(v.xyz);
        uv.push_back(v.uv);
    }
    return true;
}
}
