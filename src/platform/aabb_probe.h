#pragma once
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// NO diagnostic only. Both variants keep the identical combined visibility mask.
namespace island::box_probe {
struct Box {float lo[3],hi[3];};
struct Plane {float a,b,c,d;unsigned x,y,z;};
inline std::vector<Box> boxes;
inline bool ready=false;
inline unsigned tested=0, rejected=0, frames=0;
template<class Ids> void load(const char* root,const Ids& ids){
    ready=false;
    boxes.clear();
    auto f=std::fopen((std::string(root)+"NO.aabb").c_str(),"rb");
    if(!f)return;
    char tag[4],id[20];
    bool ok=std::fread(tag,4,1,f)==1 && !std::memcmp(tag,"BOX1",4);
    for(const auto& key:ids){
        Box b{};
        if(!ok || std::fread(id,20,1,f)!=1 || std::memcmp(&key,id,20) ||
           std::fread(&b,sizeof b,1,f)!=1){ok=false;break;}
        boxes.push_back(b);
    }
    ready=ok && std::fgetc(f)==EOF;
    std::fclose(f);
}
inline void remap(const std::vector<int>& dest){
    if(!ready)return;
    auto src=boxes;
    boxes.assign(dest.size(),Box{{1,1,1},{-1,-1,-1}});
    for(unsigned i=0;i<dest.size();i++)if(dest[i]>=0)boxes[dest[i]]=src[i];
}
struct Frustum {
    bool filtered=false;
    Plane planes[5];
    const float* view;
    template<class Renderer> void setup(const Renderer& r){
        ++frames;
        view=r.view_matrix().data();
        auto& s=r.view_shape();
        // Outward normals. Match inside_frustum's four side planes and near plane.
        auto make=[&](float x,float y,float z,float w){
            auto dot=[&](int i){return x*view[i]+y*view[i+1]+z*view[i+2];};
            float a=dot(0),b=dot(4),c=dot(8);
            return Plane{a,b,c,dot(12)+w,unsigned(a<0),unsigned(b<0),unsigned(c<0)};
        };
        planes[0]=make(s.cos_x_,0,s.sin_x_,0);
        planes[1]=make(-s.cos_x_,0,s.sin_x_,0);
        planes[2]=make(0,s.cos_y_,s.sin_y_,0);
        planes[3]=make(0,-s.cos_y_,s.sin_y_,0);
        planes[4]=make(0,0,1,r.render_camera().near_z_);
    }
    bool visible(const Box& box)const{
        ++tested;
        if(intersects(box))return true;
        ++rejected;
        return false;
    }
    bool intersects(const Box& box)const{
        for(auto& p:planes){
            float x=p.x?box.hi[0]:box.lo[0];
            float y=p.y?box.hi[1]:box.lo[1];
            float z=p.z?box.hi[2]:box.lo[2];
            if(p.a*x+p.b*y+p.c*z+p.d>.1f)return false;
        }
        return true;
    }
};
}
