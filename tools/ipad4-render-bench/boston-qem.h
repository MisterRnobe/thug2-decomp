#pragma once
#include "boston-lod.h"
#include <set>

// Host only. Endpoint QEM keeps the result inside the original chart bounds.
// Work on welded positions, retaining a separate triangle corner for each UV seam.
namespace boston_qem {
using namespace boston_lod;
using boston_lod::Vertex;
struct Quadric {
    double a[4][4]{};
    void plane(Point n, Point p, double weight) {
        double len=std::sqrt(dot(n,n));
        if(len<1e-10)return;
        double v[]={n[0]/len,n[1]/len,n[2]/len,0};
        for(int i=0;i<3;i++)v[3]-=p[i]*v[i];
        for(int i=0;i<4;i++)for(int j=0;j<4;j++)a[i][j]+=weight*v[i]*v[j];
    }
    void add(const Quadric& q){
        for(int i=0;i<4;i++)for(int j=0;j<4;j++)a[i][j]+=q.a[i][j];
    }
    double cost(Point p)const{
        double v[]={p[0],p[1],p[2],1},s=0;
        for(int i=0;i<4;i++)for(int j=0;j<4;j++)s+=v[i]*a[i][j]*v[j];
        return std::max(0.,s);
    }
};
using Face=std::array<unsigned,3>;
using Edge=std::pair<unsigned,unsigned>;
inline Edge edge(unsigned a,unsigned b){return std::minmax(a,b);}
inline std::vector<Vertex> reduce(std::span<const Vertex> src,float error,float limit){
    if(src.size()<=6)return {};
    std::map<Point,unsigned> index;
    std::vector<Point> p;
    std::vector<Face> faces;
    std::vector<unsigned> original;
    std::map<Edge,std::vector<Point>> planes;
    for(unsigned i=0;i<src.size();i+=3){
        Face f{};
        for(int j=0;j<3;j++){
            auto t=src[i+j].position;
            Point v{t[0],t[1],t[2]};
            auto [it,added]=index.emplace(v,p.size());
            if(added)p.push_back(v);
            f[j]=it->second;
        }
        original.push_back(i);
        faces.push_back(f);
        auto n=normal(p[f[0]],p[f[1]],p[f[2]]);
        for(int j=0;j<3;j++)planes[edge(f[j],f[(j+1)%3])].push_back(n);
    }
    std::vector<Quadric> q(p.size());
    for(auto f:faces){
        auto n=normal(p[f[0]],p[f[1]],p[f[2]]);
        for(auto i:f)q[i].plane(n,p[i],1);
    }
    // Perpendicular boundary planes penalise rounding off the outline.
    for(auto& [e,ns]:planes)if(ns.size()==1){
        auto [a,b]=e;
        auto n=normal(Point{},delta(p[a],p[b]),ns.front());
        for(auto i:{a,b})q[i].plane(n,p[a],1);
    }
    float peak=std::max_element(p.begin(),p.end(),[](Point a,Point b){return a[1]<b[1];})->at(1);
    while(faces.size()>2){
        std::map<Edge,unsigned> edges;
        std::vector<std::set<unsigned>> adj(p.size());
        for(auto f:faces)for(int j=0;j<3;j++){
            auto a=f[j],b=f[(j+1)%3];
            ++edges[edge(a,b)];adj[a].insert(b);adj[b].insert(a);
        }
        std::vector<std::tuple<double,unsigned,unsigned>> candidates;
        for(auto [e,count]:edges){
            auto [a,b]=e;
            if(count>2)continue;
            auto d=delta(p[a],p[b]);
            if(dot(d,d)>limit*limit)continue;
            unsigned common=0;
            for(auto k:adj[a])common+=adj[b].count(k);
            if(common!=count)continue;
            for(int j=0;j<2;j++,std::swap(a,b)){
                if(p[a][1]==peak && p[b][1]<peak)continue;
                double cost=q[a].cost(p[b])+q[b].cost(p[b]);
                if(cost<=error*error)candidates.emplace_back(cost+1.e-7*dot(d,d),a,b);
            }
        }
        std::sort(candidates.begin(),candidates.end());
        bool changed=false;
        for(auto [cost,a,b]:candidates){
            bool valid=true,top=false;
            std::vector<Face> next;
            std::vector<unsigned> ids;
            for(unsigned k=0;k<faces.size();k++){
                Face f=faces[k];
                for(auto& i:f)if(i==a)i=b;
                if(f[0]==f[1]||f[1]==f[2]||f[2]==f[0])continue;
                auto get=[&](Face t){return normal(p[t[0]],p[t[1]],p[t[2]]);};
                auto n=get(faces[k]),m=get(f);
                float c=dot(n,m);
                if(c<=0 || c*c<.65f*dot(n,n)*dot(m,m)){valid=false;break;}
                for(auto i:f)top|=p[i][1]==peak;
                next.push_back(f);ids.push_back(original[k]);
            }
            if(!valid||!top||next.size()<2)continue;
            faces.swap(next);original.swap(ids);q[b].add(q[a]);changed=true;
            break;
        }
        if(!changed)break;
    }
    if(faces.size()*3==src.size())return {};
    std::vector<Vertex> out;
    for(unsigned k=0;k<faces.size();k++)for(int j=0;j<3;j++){
        auto v=src[original[k]+j];
        auto& xyz=p[faces[k][j]];
        std::copy(xyz.begin(),xyz.end(),v.position);
        out.push_back(v);
    }
    return out;
}
}
