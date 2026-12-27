#pragma once
#include "soc_test.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <numeric>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

// Diagnostic only. Indices refer to one exact ordering of the NO opaque pass.
namespace island::cube {
struct Key { int32_t x,y,z; auto operator<=>(const Key&) const = default; };
struct Row { Key key; uint32_t mask[92]; };
struct Identity { uint32_t material; float x,y,z,r; auto operator<=>(const Identity&) const = default; };
static_assert(sizeof(Row)==380 && sizeof(Identity)==20);
inline std::vector<Row> rows;
inline std::vector<Identity> ids;
inline bool enabled=false, checked=false, active=false;
inline double spacing=4;
inline unsigned attempts=0,hits=0,removed=0;
inline bool load(const char* root){
    auto f=std::fopen((std::string(root)+"NO.cube").c_str(),"rb");
    if(!f)return false;
    uint32_t h[3]{};
    bool ok=std::fread(h,sizeof(h),1,f)==1 && (h[0]==0x31425543 || h[0]==0x32425543) && h[1]==2938 && h[2] && h[2]<50000;
    if(ok){
        spacing=h[0]==0x32425543 ? 2 : 4;
        ids.resize(h[1]);rows.resize(h[2]);
        ok=std::fread(ids.data(),20,h[1],f)==h[1] && std::fread(rows.data(),380,h[2],f)==h[2] &&
           std::fgetc(f)==EOF && std::is_sorted(rows.begin(),rows.end(),[](auto& a,auto& b){return a.key<b.key;});
    }
    std::fclose(f);
    if(!ok){rows.clear();ids.clear();}
    if(ok){
        if(spacing==2 && yaw_pvs::load(root,rows.size())){
            soc::ready=true;
            box_probe::load(root,ids);
        }
        else soc::load(root);
    }
    return active=ok;
}
template<class Point> int lookup(const Point& camera){
    auto index=[](float x,double size){return int32_t(std::floor(x*.0254/size));};
    Key key{index(camera[0],spacing),index(camera[1],spacing/2),index(camera[2],spacing)};
    auto it=std::lower_bound(rows.begin(),rows.end(),key,[](auto& a,Key b){return a.key<b;});
    if(it==rows.end() || it->key!=key)return -1;
    return int(it-rows.begin());
}
template<class List,class Point,class Candidates,class Mask>
void apply(const List& list,const Point& camera,Candidates& candidates,Mask& mask){
    yaw_pvs::row=-1;
    if(list.size()!=ids.size())return;
    if(!checked){
        // The game can reorder opaque meshes at startup. Match by material
        // and sphere once. Never reject a member of an ambiguous group.
        std::vector<Identity> live;
        for(auto* mesh:list){
            auto c=mesh->centre();
            live.push_back({uint32_t(mesh->material()?mesh->material()->checksum():0),c[0],c[1],c[2],mesh->radius()});
        }
        auto order=[](const auto& keys){
            std::vector<unsigned> idx(keys.size());
            std::iota(idx.begin(),idx.end(),0u);
            std::sort(idx.begin(),idx.end(),[&](unsigned a,unsigned b){return keys[a]<keys[b];});
            return idx;
        };
        auto from=order(ids),to=order(live);
        std::vector<int> dest(ids.size(),-1);
        unsigned mapped=0;
        for(unsigned i=0;i<ids.size();++i){
            const auto& id=ids[from[i]];
            if(id!=live[to[i]]){
                std::fprintf(stderr,"cube mismatch %u\n",i);
                ids.clear();return;
            }
            if((i && id==ids[from[i-1]]) || (i+1<ids.size() && id==ids[from[i+1]]))continue;
            dest[from[i]]=to[i];
            ++mapped;
        }
        for(auto& row:rows){
            std::array<uint32_t,92> bits{};
            for(unsigned w=0;w<92;++w){
                for(auto v=row.mask[w];v;v&=v-1){
                    unsigned k=w*32+std::countr_zero(v);
                    if(k>=dest.size() || dest[k]<0)continue;
                    unsigned n=dest[k];
                    bits[n/32]|=1u<<(n%32);
                }
            }
            std::copy(bits.begin(),bits.end(),row.mask);
        }
        std::fprintf(stderr,"cube mapped %u\n",mapped);
        if(!yaw_pvs::available())soc::remap(dest);
        else yaw_pvs::remap(dest);
        box_probe::remap(dest);
        checked=true;
    }
    ++attempts;
    yaw_pvs::row=lookup(camera);
    if(yaw_pvs::row<0)return;
    const auto* it=&rows[yaw_pvs::row];
    ++hits;
    for(unsigned w=0;w<candidates.words.size();++w){
        auto drop=it->mask[w]&candidates.words[w]&~candidates.movers[w];
        candidates.words[w]&=~drop;
        for(;drop;drop&=drop-1){
            mask[w*32+std::countr_zero(drop)]=0;
            ++removed;
        }
    }
}
}
