#pragma once
#include "directional_pvs.h"
#include "aabb_probe.h"
#include <arm_neon.h>
#include <cmath>
#include <cstring>
#include <vector>
#include <cstdio>
#include <string>
namespace island::soc {
struct V{float x,y,z;};
inline V sub(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
struct Tri{V a,b,c;};
struct Box{V center,extent;};
struct Entry{Box box;unsigned start,count;bool valid;};
inline std::vector<Entry> entries;
inline std::vector<Tri> triangles;
inline bool ready=false, enabled=false;
inline unsigned frames=0,removed=0;
inline void load(const char* root){
    auto f=std::fopen((std::string(root)+"NO.depth").c_str(),"rb");
    if(!f)return;
    struct Record{unsigned id,n;V lo,hi;} r;
    entries.assign(2938,{});triangles.clear();
    while(std::fread(&r,sizeof r,1,f)){
        unsigned first=triangles.size();
        if(r.id>=entries.size() || r.n>100000-first)break;
        triangles.resize(first+r.n);
        if(r.n && std::fread(triangles.data()+first,sizeof(Tri),r.n,f)!=r.n)break;
        V e=sub(r.hi,r.lo); e={e.x/2,e.y/2,e.z/2};
        entries[r.id]={{sub(r.hi,e),e},first,r.n,true};
    }
    ready=std::feof(f) && triangles.size()==9732;
    std::fclose(f);
}
inline void remap(const std::vector<int>& dest){
    if(!ready)return;
    auto old=entries;entries.assign(dest.size(),{});
    for(unsigned i=0;i<dest.size();i++)if(dest[i]>=0)entries[dest[i]]=old[i];
}
constexpr int w=128,h=96;
constexpr float focal=.35f*w;
struct Camera{V eye;};
#ifdef THUG2_BAKE_WORKERS
alignas(64) inline thread_local float zbuf[w*h];
inline thread_local float dx,dz;
inline thread_local Camera cam;
#else
alignas(64) inline float zbuf[w*h];
inline float dx,dz;
inline Camera cam;
#endif
static inline int mini(int a,int b){return a<b?a:b;}
static inline int maxi(int a,int b){return a>b?a:b;}
static inline float low(float a,float b){return a<b?a:b;}
static inline float high(float a,float b){return a>b?a:b;}
static inline V transform(V p){
 V a=sub(p,cam.eye);return {a.x*dz-a.z*dx,a.y,a.z*dz+a.x*dx};
}
static inline V project(V a){
 float r=1.f/a.z;
 return {a.x*focal*r+.5f*w,a.y*focal*r+.5f*h,r};
}
struct Edge{float x,y,c;};
static inline Edge edge(V a,V b){
 float x=a.y-b.y,y=b.x-a.x;
 return {x,y,-x*a.x-y*a.y};
}
static inline float eval(Edge e,float x,float y){return (e.x*x+e.y*y)+e.c;}
static inline float32x4_t eval4(Edge e,float32x4_t x,float y){
 return vaddq_f32(vaddq_f32(vmulq_n_f32(x,e.x),vdupq_n_f32(e.y*y)),vdupq_n_f32(e.c));
}
template<bool simd> static inline void raster(V a,V b,V c,bool strict){
 a=project(a);b=project(b);c=project(c);
 Edge u=edge(b,c),v=edge(c,a),s=edge(a,b);
 float det=eval(s,c.x,c.y);
 if(det<2.f)return;
 int l=maxi(0,int(low(a.x,low(b.x,c.x)))),r=mini(w-1,int(high(a.x,high(b.x,c.x))));
 int y0=maxi(0,int(low(a.y,low(b.y,c.y)))),y1=mini(h-1,int(high(a.y,high(b.y,c.y))));
 if(l>r||y0>y1)return;
 float inv=1.f/det;
 Edge d{(u.x*a.z+v.x*b.z+s.x*c.z)*inv,(u.y*a.z+v.y*b.z+s.y*c.z)*inv,(u.c*a.z+v.c*b.z+s.c*c.z)*inv};
 if(strict){
    u.c-=.5f*(fabsf(u.x)+fabsf(u.y));v.c-=.5f*(fabsf(v.x)+fabsf(v.y));s.c-=.5f*(fabsf(s.x)+fabsf(s.y));
    d.c-=.5f*(fabsf(d.x)+fabsf(d.y));
 }
 for(int j=y0;j<=y1;++j){
    float y=j+.5f;float* p=zbuf+j*w;
    if(simd){
        const float32x4_t shift={.5f,1.5f,2.5f,3.5f};
        for(int i=l&~3;i<=r;i+=4){
            float32x4_t x=vaddq_f32(shift,vdupq_n_f32(float(i)));
            float32x4_t e=vminq_f32(eval4(u,x,y),vminq_f32(eval4(v,x,y),eval4(s,x,y)));
            float32x4_t old=vld1q_f32(p+i);
            vst1q_f32(p+i,vbslq_f32(vcgeq_f32(e,vdupq_n_f32(0)),vmaxq_f32(old,eval4(d,x,y)),old));
        }
    }else{
        for(int i=l;i<=r;i++){
            float x=i+.5f;
            if(eval(u,x,y)>=0&&eval(v,x,y)>=0&&eval(s,x,y)>=0)p[i]=high(p[i],eval(d,x,y));
        }
    }
 }
}
constexpr bool clipNear=true, distant=false;
template<bool simd> static inline void draw(Tri t,bool strict){
 V a=transform(t.a),b=transform(t.b),c=transform(t.c);
 const float farZ=high(a.z,high(b.z,c.z));
 constexpr float plane=12;
 if(farZ<plane || (!distant && farZ>2362))return;
 if(low(a.z,low(b.z,c.z))>=plane){raster<simd>(a,b,c,strict);return;}
 if(!clipNear)return;
 // Clip in view space before perspective division. Preserve winding.
 V poly[4],prev=c;
 int n=0;
 const V verts[]={a,b,c};
 for(auto v:verts){
    if((prev.z<plane)!=(v.z<plane)){
        const V p=prev.z<plane?prev:v,q=prev.z<plane?v:prev;
        float u=(plane-p.z)/(q.z-p.z);
        poly[n++]={p.x+(q.x-p.x)*u,p.y+(q.y-p.y)*u,plane};
    }
    if(v.z>=plane)poly[n++]=v;
    prev=v;
 }
 for(int j=2;j<n;++j)raster<simd>(poly[0],poly[j-1],poly[j],strict);
}
static inline bool hidden(const Box& box,int pad){
 V a=transform(box.center),b=box.extent;
 float ex=fabsf(dz)*b.x+fabsf(dx)*b.z,ez=fabsf(dx)*b.x+fabsf(dz)*b.z;
 float nearZ=a.z-ez;
 if(nearZ<=40)return false;
 float m=focal/nearZ,n=focal/(a.z+ez);
 float l=a.x-ex,r=a.x+ex,t=a.y-b.y,u=a.y+b.y;
 float x0=l*(l<0?m:n)+w*.5f,x1=r*(r>0?m:n)+w*.5f;
 float y0=t*(t<0?m:n)+h*.5f,y1=u*(u>0?m:n)+h*.5f;
 if(x0<pad||y0<pad||x1>=w-pad||y1>=h-pad)return false;
 int L=int(x0)-pad,R=int(x1)+pad,T=int(y0)-pad,B=int(y1)+pad;
 float limit=1.f/(nearZ-40.f);
 for(int y=T;y<=B;y++){
    float* row=zbuf+w*y;
    for(int x=L;x<=R;x++)if(row[x]<=limit)return false;
 }
 return true;
}

template<class List,class CameraT,class Candidates,class Mask>
void apply(const List& list,const CameraT& camera,Candidates& candidates,Mask& mask){
    if(!ready || (!enabled && !box_probe::ready))return;
    if(yaw_pvs::available()){
        frames+=yaw_pvs::apply(camera,candidates,mask,removed);
        return;
    }
    if(list.size()!=entries.size())return;
    auto& p=camera.position;
    cam.eye={p[0],p[1],p[2]};
    dx=-camera.backward[0];dz=-camera.backward[2];
    float length=std::sqrt(dx*dx+dz*dz);
    if(!(length>.2f))return;
    dx/=length;dz/=length;
    ++frames;
    std::memset(zbuf,0,sizeof zbuf);
    auto fixed=[&](unsigned i){return entries[i].valid && !(candidates.movers[i/32]&(1u<<(i%32)));};
    candidates.each([&](unsigned i){
        if(!fixed(i))return;
        auto& e=entries[i];
        if(!e.count)return;
        unsigned flags=list[i]->flags();
        if(!(flags&0x40) || (flags&0x210))return;
        for(unsigned j=0;j<e.count;++j)draw<true>(triangles[e.start+j],false);
    });
    candidates.each([&](unsigned i){
        if(fixed(i) && hidden(entries[i].box,1)){
            candidates.words[i/32]&=~(1u<<(i%32));
            mask[i]=0;++removed;
        }
    });
}
}
