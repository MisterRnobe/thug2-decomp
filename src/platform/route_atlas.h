#pragma once
#include "cube_visibility.h"
#include <fstream>
#include <limits>

// Diagnostic atlas for one survey. Index order is verified before using any mask.
namespace island::atlas {
using Key=std::array<int32_t,5>;
inline bool active=false,enabled=false,checked=false;
inline unsigned passes=0,hits=0,directional=0;
inline std::vector<Key> keys;
inline std::vector<uint32_t> masks;
inline std::vector<cube::Identity> ids;
inline unsigned width=0;
inline bool load(const char* root,const std::string& city){
    std::ifstream in(std::string(root)+"tour.map",std::ios::binary);
    char magic[4],map[4];
    uint32_t n=0,m=0;
    auto read=[&](void* data,size_t bytes){return bool(in.read(static_cast<char*>(data),bytes));};
    if(!read(magic,4)||std::memcmp(magic,"TVR1",4)||!read(map,4)||map[3]||city!=map||
       !read(&n,4)||!read(&m,4)||!n||n>65535||!m||m>100000)return false;
    width=(n+31)/32;
    if(m>16000000/width)return false;
    ids.resize(n);
    auto& boxes=box_probe::boxes;
    boxes.resize(n);
    if(!read(ids.data(),20*n)||!read(boxes.data(),24*n))return false;
    keys.resize(m);
    masks.resize(m*width);
    for(unsigned i=0;i<m;i++){
        if(!read(&keys[i],20)||!read(masks.data()+i*width,4*width)||
           (i && keys[i]<=keys[i-1]))return false;
    }
    return active=in.peek()==EOF;
}
template<class List> bool bindScene(const List& list){
    if(checked)return true;
    std::vector<cube::Identity> live;
    for(auto* mesh:list){
        auto c=mesh->centre();
        live.push_back({uint32_t(mesh->material()?mesh->material()->checksum():0),c[0],c[1],c[2],mesh->radius()});
    }
    auto sorted=[](const auto& a){
        std::vector<unsigned> idx(a.size());
        std::iota(idx.begin(),idx.end(),0u);
        std::sort(idx.begin(),idx.end(),[&](unsigned x,unsigned y){return a[x]<a[y];});
        return idx;
    };
    auto from=sorted(ids),to=sorted(live);
    std::vector<int> dest(ids.size(),-1);
    for(unsigned j=0;j<ids.size();++j){
        auto& id=ids[from[j]];
        if(id!=live[to[j]])return false;
        if((j && id==ids[from[j-1]]) || (j+1<ids.size() && id==ids[from[j+1]]))continue;
        dest[from[j]]=to[j];
    }
    std::vector<uint32_t> copy(width);
    for(unsigned r=0;r<keys.size();++r){
        auto* p=masks.data()+r*width;
        std::fill(copy.begin(),copy.end(),0u);
        for(unsigned w=0;w<width;++w){
            for(unsigned b=p[w];b;b&=b-1){
                unsigned i=w*32+std::countr_zero(b);
                if(i>=dest.size()||dest[i]<0)continue;
                unsigned k=dest[i];
                copy[k/32]|=1u<<(k%32);
            }
        }
        std::copy(copy.begin(),copy.end(),p);
    }
    box_probe::ready=true;
    box_probe::remap(dest);
    return checked=true;
}
template<class Camera> const uint32_t* find(const Camera& camera){
    const auto& p=camera.position;
    float x=-camera.backward[0],z=-camera.backward[2];
    int h=int(std::lround(std::atan2(x,z)*(32.f/6.28318530718f)))&31;
    for(int div:{4,2,1,0}){
        if(div && x*x+z*z<=.04f)continue;
        auto at=[&](int axis){return int(std::floor(p[axis]*.0254*std::max(1,div)/(axis==1?1:2)));};
        Key k{at(0),at(1),at(2),div?h:-1,std::max(1,div)};
        auto it=std::lower_bound(keys.begin(),keys.end(),k);
        if(it!=keys.end() && *it==k){
            ++hits;
            directional+=div!=0;
            return masks.data()+(it-keys.begin())*width;
        }
    }
    return nullptr;
}
template<class Camera,class Candidates> void select(const Camera& camera,Candidates& c){
    ++passes;
    const auto* drop=find(camera);
    for(unsigned i=0;i<width;++i)c.words[i]=drop?(~drop[i]|c.movers[i]):~0u;
    if(unsigned tail=ids.size()%32)c.words.back()&=(1u<<tail)-1;
}
}
