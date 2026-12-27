#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

// Diagnostic extension to the NO route atlas. Indices use the same order as NO.cube.
namespace island::yaw_pvs {
struct Sector { int row,heading; std::array<uint32_t,92> bits; };
static_assert(sizeof(Sector)==376);
inline std::vector<Sector> sectors;
inline int row=-1,division=1;
using Bits=std::array<uint32_t,92>;
struct Region { uint32_t key,offset,div; };
static_assert(sizeof(Region)==12);
inline std::vector<Region> regions;
inline std::vector<uint16_t> references;
inline std::vector<Bits> pool;
inline bool available(){ return !regions.empty() || !sectors.empty(); }

inline bool combined(FILE* f,const char* root,uint32_t* h,unsigned rows){
    uint32_t counts[2]{};
    if(h[1]!=rows || !h[3] || h[3]>50000 || std::fread(counts,sizeof counts,1,f)!=1 ||
       !counts[0] || counts[0]>h[3]*64 || !counts[1] || counts[1]>65535)return false;
    auto cube=std::fopen((std::string(root)+"NO.cube").c_str(),"rb");
    if(!cube)return false;
    uint32_t hash=2166136261u;
    unsigned char buf[4096];
    while(auto n=std::fread(buf,1,sizeof buf,cube))
        for(size_t i=0;i<n;++i)hash=(hash^buf[i])*16777619u;
    std::fclose(cube);
    if(hash!=h[2])return false;
    std::vector<Region> dir(h[3]);
    std::vector<uint16_t> refs(counts[0]);
    std::vector<Bits> masks(counts[1]);
    if(std::fread(dir.data(),sizeof(Region),dir.size(),f)!=dir.size() ||
       std::fread(refs.data(),2,refs.size(),f)!=refs.size() ||
       std::fread(masks.data(),sizeof(Bits),masks.size(),f)!=masks.size() || std::fgetc(f)!=EOF)return false;
    uint32_t next=0,prev=0;
    for(auto& r:dir){
        if((next && r.key<=prev) || r.key>=rows*33 || r.offset!=next ||
           (r.div!=1 && r.div!=2 && r.div!=4))return false;
        prev=r.key;
        next+=r.div*r.div*r.div;
    }
    if(next!=refs.size())return false;
    for(auto ref:refs)if(ref>=masks.size())return false;
    for(auto& bits:masks)if(bits.back()>>26)return false;
    regions.swap(dir);references.swap(refs);pool.swap(masks);
    return true;
}
inline bool load(const char* root,unsigned rows){
    sectors.clear();regions.clear();references.clear();pool.clear();
    auto f=std::fopen((std::string(root)+"NO.yaw").c_str(),"rb");
    if(!f)return false;
    uint32_t h[4]{};
    bool ok=std::fread(h,sizeof h,1,f)==1;
    if(ok && h[0]==0x314d4f43){
        ok=combined(f,root,h,rows);
        std::fclose(f);
        return ok;
    }
    unsigned div=(h[0]>>24)-48u;
    ok=ok && (h[0]&0xffffff)==0x574159 && (div==1 || div==2 || div==4) && h[1]==rows &&
            h[2]==32 && h[3] && h[3]<=150000 && h[3]<=rows*div*div*div*32;
    if(ok){
        sectors.resize(h[3]);
        ok=std::fread(sectors.data(),sizeof(Sector),h[3],f)==h[3] && std::fgetc(f)==EOF;
        int previous=-1;
        for(auto& s:sectors){
            if(unsigned(s.row)>=rows*div*div*div || unsigned(s.heading)>=32 || s.row*32+s.heading<=previous){ok=false;break;}
            previous=s.row*32+s.heading;
        }
    }
    std::fclose(f);
    if(!ok)sectors.clear();
    else division=int(div);
    return ok;
}
inline void remap(const std::vector<int>& dest){
    auto convert=[&](Bits& bits){
        std::array<uint32_t,92> mask{};
        for(unsigned w=0;w<bits.size();++w){
            for(auto v=bits[w];v;v&=v-1){
                unsigned i=w*32+std::countr_zero(v);
                if(i>=dest.size() || dest[i]<0)continue;
                int n=dest[i];
                mask[n/32]|=1u<<(n%32);
            }
        }
        bits=mask;
    };
    for(auto& s:sectors)convert(s.bits);
    for(auto& b:pool)convert(b);
}
template<class Camera> const Bits* lookup(const Camera& camera){
    if(row<0)return nullptr;
    float x=-camera.backward[0],z=-camera.backward[2];
    if(!(x*x+z*z>.04f))return nullptr;
    int heading=int(std::lround(std::atan2(x,z)*(32.f/6.28318530718f)))&31;
    auto cell=[&](int div){
        if(div==1)return 0;
        auto local=[div](float v,double spacing){
            return int(std::floor(v*.0254/spacing*div))&(div-1);
        };
        const auto& p=camera.position;
        return (local(p[2],2)*div+local(p[1],1))*div+local(p[0],2);
    };
    const Bits* bits=nullptr;
    if(!regions.empty()){
        auto find=[](uint32_t key)->const Region*{
            auto it=std::lower_bound(regions.begin(),regions.end(),key,
                [](const Region& r,uint32_t k){return r.key<k;});
            return it!=regions.end() && it->key==key ? &*it : nullptr;
        };
        auto region=find(row*33+heading);
        if(!region)region=find(row*33+32);
        if(!region)return nullptr;
        bits=&pool[references[region->offset+cell(region->div)]];
    }else{
        int index=row*division*division*division+cell(division);
        int key=index*32+heading;
        auto it=std::lower_bound(sectors.begin(),sectors.end(),key,
            [](const Sector& s,int k){return s.row*32+s.heading<k;});
        if(it==sectors.end() || it->row!=index || it->heading!=heading)return nullptr;
        bits=&it->bits;
    }
    return bits;
}
template<class Camera,class Candidates,class Mask>
bool apply(const Camera& camera,Candidates& candidates,Mask& mask,unsigned& removed){
    auto bits=lookup(camera);
    if(!bits)return false;
    for(unsigned w=0;w<candidates.words.size();++w){
        auto drop=(*bits)[w]&candidates.words[w]&~candidates.movers[w];
        candidates.words[w]&=~drop;
        for(;drop;drop&=drop-1){
            mask[w*32+std::countr_zero(drop)]=0;
            ++removed;
        }
    }
    return true;
}
}
