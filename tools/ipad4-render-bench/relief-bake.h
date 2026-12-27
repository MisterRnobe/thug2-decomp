#pragma once
#include "platform/relief.h"
#include <cstdlib>
#include "boston-qem.h"

namespace relief_bake {
using namespace island::relief;
using V=render::mobile::Vertex;
using P=boston_lod::Point;

// Choose the least foreshortened chart. Use the nearest side for open
// architecture, where winding can differ between neighbouring strips.
static int chart(const Building& b,const Triangle& t){
    auto p=[&](int i){auto a=t.v[i].p;return P{a[0],a[1],a[2]};};
    auto n=boston_lod::normal(p(0),p(1),p(2));
    if(boston_lod::dot(n,n)<1.e-8f)return -1;
    int f=0;
    for(int k:{2,4})if(std::abs(n[axes[k/2][2]])>std::abs(n[axes[f/2][2]]))f=k;
    int z=axes[f/2][2];
    return f+((p(0)[z]+p(1)[z]+p(2)[z])/3.f>(b.s.lo[z]+b.s.hi[z])*.5f);
}

static void save(Buildings& parts,const Images& images,int side,const char* path,bool qem=false){
    std::vector<Mesh> meshes;
    std::vector<Corner> corners;
    std::vector<Pixel> pixels(side*side,{133,128,120,255});
    // A broad mesh may contain thin mouldings and a large wall. Give each
    // direction its own bounds and exclude unrelated overlapping surfaces.
    Buildings charts;
    if(std::getenv("BO_TIGHT_CHARTS")){
        for(auto& [id,b]:parts)for(auto& t:b.triangles){
            int f=chart(b,t);
            if(f<0)continue;
            auto& view=charts[id*6+f];
            if(view.triangles.empty())for(int k=0;k<3;k++)
                view.s.lo[k]=view.s.hi[k]=t.v[0].p[k];
            view.s.face[f].w=1;
            for(auto& v:t.v)for(int k=0;k<3;k++){
                view.s.lo[k]=std::min(view.s.lo[k],v.p[k]);
                view.s.hi[k]=std::max(view.s.hi[k],v.p[k]);
            }
            view.triangles.push_back(t);
        }
        pack(charts,side,true);
    }
    // Reserve atlas space only for charts referenced by real faces.
    for(auto& [id,b]:parts)
        for(auto& t:b.triangles)if(int f=chart(b,t);f>=0)b.s.face[f].w=1;
    if(charts.empty())pack(parts,side,true);
    unsigned original=0,counts[3]{},empty=0;
    for(auto& [id,b]:parts){
        std::vector<V> source;
        auto projection=[&](unsigned f)->const Building&{
            return charts.empty()?b:charts.at(id*6+f);
        };
        auto project=[&](V& v){
            unsigned f=v.bgra;
            auto& s=projection(f).s;
            auto tile=s.face[f];
            for(int i=0;i<2;i++){
                int a=axes[f/2][i];
                float r=(v.position[a]-s.lo[a])/std::max(.001f,s.hi[a]-s.lo[a]);
                v.uv[i]=((i?tile.y:tile.x)+std::clamp(r,0.f,1.f)*(i?tile.h:tile.w))/side;
            }
        };
        for(int f=0;f<6;f++){
            if(!b.s.face[f].w)continue;
            auto& view=projection(f);
            auto tile=view.s.face[f];
            if(!qem && !bake(view,f,images,side,pixels)){
                // Thin trim can miss every texel centre. Sample its own
                // material instead of leaving the neutral clear colour.
                ++empty;
                auto& t=*std::find_if(b.triangles.begin(),b.triangles.end(),
                                      [&](auto& t){return chart(b,t)==f;});
                auto avg=[&](auto fn){return (fn(t.v[0])+fn(t.v[1])+fn(t.v[2]))/3.;};
                auto colour=[&](int shift){return avg([&](auto& v){return (v.colour>>shift)&255;})/255.;};
                auto rgb=bake_pixels::combine(*t.m,colour(24),[&](unsigned layer){
                    auto& pass=t.m->passes[layer];
                    auto coord=[&](int a){return avg([&](auto& v){return v.uv[layer][a];});};
                    return bake_pixels::sample(images.at(pass.texture),pass,coord(0),coord(1));
                });
                Pixel px{0,0,0,255};
                for(int c=0;c<3;c++)px[c]=std::lround(255*std::clamp(2*rgb[c]*colour(16-8*c),0.,1.));
                for(int y=tile.y-2;y<tile.y+tile.h+2;y++)
                    for(int x=tile.x-2;x<tile.x+tile.w+2;x++)pixels[y*side+x]=px;
            }
            for(auto& t:b.triangles)if(chart(b,t)==f){
                for(auto& v:t.v){
                    V o{};
                    o.bgra=f; // chart ID for reprojection after QEM
                    std::copy_n(v.p,3,o.position);
                    project(o);
                    source.push_back(o);
                }
            }
        }
        if(source.empty())continue;
        original+=source.size()/3;
        Mesh m{id,{}};
        // The game uses inches. Simplify progressively so coarser tiers
        // never reintroduce a detail. Keep chart coordinates at surviving corners.
        for(int level=0;level<3;level++){
            constexpr float tolerance[]={9,24,48};
            constexpr float error[]={9,24,55},limit[]={90,200,400};
            auto reduced=qem ? boston_qem::reduce(source,error[level],limit[level])
                             : boston_lod::simplify(source,tolerance[level],true);
            if(qem)for(auto& v:reduced)project(v);
            if(!reduced.empty())source.swap(reduced);
            counts[level]+=source.size()/3;
            if(level && m.levels[level-1].count==source.size()){
                m.levels[level]=m.levels[level-1];
                continue;
            }
            m.levels[level]={uint32_t(corners.size()),uint32_t(source.size())};
            for(auto& v:source)corners.push_back({{v.position[0],v.position[1],v.position[2]},{v.uv[0],v.uv[1]}});
        }
        meshes.push_back(m);
    }
    island::relief::Header h{island::relief::magic,unsigned(side),unsigned(meshes.size()),unsigned(corners.size())};
    std::ofstream out(path,std::ios::binary);
    out.exceptions(std::ios::badbit|std::ios::failbit);
    out.write((char*)&h,sizeof h);
    auto write=[&](auto& v){out.write((char*)v.data(),v.size()*sizeof(v[0]));};
    write(meshes);write(corners);if(!qem)write(pixels);out.close();
    std::cout<<"relief meshes "<<meshes.size()<<" triangles "<<original<<" -> "<<counts[0]<<" / "<<counts[1]<<" / "<<counts[2]<<" fallback charts "<<empty<<"\n";
}
}
