#define THUG2_BAKE_WORKERS
#include "platform/soc_test.h"
#include <thread>
#include <atomic>
#include <fstream>
#include <iostream>
using namespace island::soc;
using Mask=std::vector<uint32_t>;
struct Row{int x,y,z;Mask mask;};
constexpr int bins=32;
constexpr double tau=6.283185307179586;
bool bit(const Mask& m,int j){return m[j/32]&(1u<<(j%32));}
Mask bake(const Row& r,int heading,int div){
    Mask result(r.mask.size());
    std::vector<unsigned> sources;
    for(unsigned i=0;i<entries.size();i++){
        auto e=entries[i];
        if(!e.valid || bit(r.mask,i))continue;
        result[i/32]|=1u<<(i%32);
        if(e.count)sources.push_back(i);
    }
    // Intersect 27 spatial samples with both angular boundaries and centre.
    for(int angle:{0,-1,1}){
        dx=std::sin((heading+angle*.5)*tau/bins);
        dz=std::cos((heading+angle*.5)*tau/bins);
        for(int x:{1,0,2})for(int y:{1,0,2})for(int z:{1,0,2}){
            cam.eye={(2*r.x+x)/(.0254f*div),(2*r.y+y)/(.0508f*div),(2*r.z+z)/(.0254f*div)};
            std::memset(zbuf,0,sizeof zbuf);
            for(unsigned i:sources){
                auto& e=entries[i];
                auto v=transform(e.box.center);auto b=e.box.extent;
                float farZ=v.z+fabsf(dx)*b.x+fabsf(dz)*b.z;
                if(farZ<12 || fabsf(v.x)>farZ*.5f*w/focal+fabsf(dz)*b.x+fabsf(dx)*b.z ||
                   fabsf(v.y)>farZ*.5f*h/focal+b.y)continue;
                for(unsigned j=0;j<e.count;++j)draw<true>(triangles[e.start+j],false);
            }
            bool any=false;
            for(unsigned k=0;k<result.size();k++){
                for(unsigned m=result[k];m;m&=m-1){
                    unsigned j=__builtin_ctz(m);
                    if(!hidden(entries[k*32+j].box,1))result[k]&=~(1u<<j);
                }
                any|=result[k]!=0;
            }
            if(!any)return result;
        }
    }
    return result;
}
int main(){
 unsigned n,count;
 auto read=[](auto& v){return bool(std::cin.read((char*)&v,sizeof v));};
 if(!read(n)||!read(count)||n>65535||count>100000)return 2;
 entries.resize(n);
 for(auto& e:entries){
    V lo,hi;
    unsigned len;
    if(!read(len)||!read(lo)||!read(hi))return 3;
    if(len==~0u)continue;
    auto b=sub(hi,lo); b={b.x/2,b.y/2,b.z/2};
    unsigned start=triangles.size();
    e={{sub(hi,b),b},start,len,true};
    triangles.resize(start+len);
    if(len&&!std::cin.read((char*)&triangles[start],len*sizeof(Tri)))return 4;
 }
 struct Job{Row r; int heading,div; Mask result;};
 std::vector<Job> jobs(count);
 for(auto& j:jobs){
    j.r.mask.resize((n+31)/32);
    if(!read(j.r.x)||!read(j.r.y)||!read(j.r.z)||!read(j.heading)||!read(j.div)||
       !std::cin.read((char*)j.r.mask.data(),j.r.mask.size()*4))return 5;
 }
 std::atomic_uint next{};
 auto work=[&]{
    for(;;){
        unsigned i=next++;
        if(i>=count)return;
        auto& j=jobs[i];
        j.result=bake(j.r,j.heading,j.div);
    }
 };
 std::vector<std::thread> threads;
 for(unsigned i=1;i<7;i++)threads.emplace_back(work);
 work();for(auto& t:threads)t.join();
 for(auto& j:jobs)std::cout.write((char*)j.result.data(),j.result.size()*4);
}
