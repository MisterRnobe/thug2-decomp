// ARM64 offline extension for the NO CUB2 diagnostic atlas.
#define THUG2_BAKE_WORKERS
#include "platform/soc_test.h"
#include <thread>
#include <atomic>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <algorithm>
#include <set>
using namespace island::soc;
using Mask=std::array<uint32_t,92>;
struct Row{int x,y,z;Mask mask;};
struct Sector{int row,heading;Mask mask;};
static_assert(sizeof(Row)==380 && sizeof(Sector)==376);
constexpr int bins=32;
constexpr double tau=6.283185307179586;
bool bit(const Mask& m,int j){return m[j/32]&(1u<<(j%32));}
Mask bake(const Row& r,int heading,int div){
    Mask result{};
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
            for(unsigned k=0;k<92;k++){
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
int main(int argc,char** argv){
    if(argc!=2 && argc!=3)return 1;
    int div=argc==2?1:std::atoi(argv[2]);
    if(div!=1 && div!=2 && div!=4)return 1;
    int volume=div*div*div;
    std::string root=std::string(argv[1])+"/";
    load(root.c_str()); if(!ready)return 2;
    std::ifstream in(root+"NO.cube",std::ios::binary);
    uint32_t header[3]{};in.read((char*)header,12);
    if(!in||header[0]!=0x32425543||header[1]!=2938||header[2]>50000)return 3;
    in.seekg(20*2938,std::ios::cur);
    std::vector<Row> rows(header[2]);
    if(!in.read((char*)rows.data(),380*rows.size()))return 4;
    std::ifstream route(root+"city.route");
    std::string label;route>>label;
    if(label!="NO")return 5;
    std::set<std::pair<int,int>> jobs;
    float x,y,z,deg;
    while(route>>label>>x>>y>>z>>deg){
        double rad=deg*tau/360;
        for(int i=0;i<(int)rows.size();++i){
            auto& r=rows[i];
            double a=2*r.x+1-x*.0254,b=2*r.z+1-z*.0254;
            double along=sin(rad)*a+cos(rad)*b;
            if(along < -6 || along>11 || fabs(cos(rad)*a-sin(rad)*b)>3 ||
               fabs(r.y+.5-y*.0254-2)>2.5)continue;
            for(int j=-2;j<=2;j++)for(int cell=0;cell<volume;++cell)
                jobs.emplace(i*volume+cell,(int(lround(deg*bins/360))+bins+j)%bins);
        }
    }
    std::cerr<<jobs.size()<<" sectors\n";
    std::vector<Sector> results;
    results.reserve(jobs.size());
    for(auto [i,j]:jobs)results.push_back({i,j,{}});
    std::atomic<unsigned> next{};
    auto worker=[&]{
        while(true){
            auto idx=next.fetch_add(1);
            if(idx>=results.size())return;
            auto& s=results[idx];
            Row r=rows[s.row/volume];
            int cell=s.row%volume;
            r.x=r.x*div+cell%div;
            r.y=r.y*div+(cell/div)%div;
            r.z=r.z*div+cell/(div*div);
            s.mask=bake(r,s.heading,div);
        }
    };
    std::vector<std::thread> pool;
    for(int i=0;i<7;i++)pool.emplace_back(worker);
    worker();
    for(auto& t:pool)t.join();
    std::ofstream out(root+"NO.yaw",std::ios::binary);
    uint32_t h[]={0x30574159u+(unsigned(div)<<24),header[2],bins,uint32_t(results.size())};
    out.write((char*)h,sizeof h);
    out.write((char*)results.data(),results.size()*sizeof(Sector));
    out.close();
    return !out;
}
