#pragma once
#include "render_mobile/geometry.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <tuple>

namespace boston_lod {
using Point = std::array<float,3>;
using render::mobile::Vertex;
inline Point delta(Point a, Point b) {
    return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};
}
inline float dot(Point a, Point b) {
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}
inline Point normal(Point a, Point b, Point c) {
    auto u=delta(b,a), v=delta(c,a);
    return {u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]};
}

// Weld position seams within a single draw. Keep the original atlas corners
// for every surviving face. Bound displacement even across repeated joins.
inline std::vector<Vertex> simplify(std::span<const Vertex> input, float inches, bool keepPeak=false) {
    if (input.size()<12) return {};
    std::map<Point,unsigned> ids;
    std::vector<Point> points;
    std::vector<unsigned> idx;
    for (auto& v:input) {
        Point p{v.position[0],v.position[1],v.position[2]};
        for(float c:p) if(!std::isfinite(c)) return {};
        auto [it,added]=ids.emplace(p,points.size());
        if (added) points.push_back(p);
        idx.push_back(it->second);
    }
    auto peak=std::max_element(points.begin(),points.end(),[](auto& a,auto& b){return a[1]<b[1];});
    std::vector<std::tuple<float,unsigned,unsigned>> edges;
    for(unsigned i=0;i<idx.size();i+=3) {
        for(unsigned j=0;j<3;j++) {
            unsigned a=idx[i+j], b=idx[i+(j+1)%3];
            auto d=delta(points[a],points[b]);
            if(a!=b && dot(d,d)<=inches*inches)
                edges.emplace_back(dot(d,d),std::min(a,b),std::max(a,b));
        }
    }
    std::sort(edges.begin(),edges.end());
    std::vector<unsigned> rep(points.size());
    std::iota(rep.begin(),rep.end(),0);
    for(auto [cost,x,y]:edges) {
        unsigned a=rep[x], b=rep[y];
        if(a==b) continue;
        for(int direction=0;direction<2;direction++,std::swap(a,b)){
            // Preserve the highest ridge and corners of gables, including flat tops.
            if(keepPeak && points[a][1]==(*peak)[1] && points[b][1]<(*peak)[1])continue;
            bool valid=true;
            for(unsigned k=0;k<points.size();k++) if(rep[k]==a) {
                auto d=delta(points[k],points[b]);
                if(dot(d,d)>inches*inches) { valid=false; break; }
            }
            for(unsigned i=0;valid && i<idx.size();i+=3) {
                auto replace=[&](unsigned j){auto p=rep[idx[i+j]];return p==a?b:p;};
                auto u=replace(0),v=replace(1),w=replace(2);
                if(u==v || u==w || v==w) continue;
                auto n=normal(points[idx[i]],points[idx[i+1]],points[idx[i+2]]);
                auto m=normal(points[u],points[v],points[w]);
                float t=dot(n,m);
                if(dot(n,n)>0 && (t<=0 || t*t<0.5f*dot(n,n)*dot(m,m))) valid=false;
            }
            if(valid){
                for(auto& p:rep) if(p==a) p=b;
                break;
            }
        }
    }
    std::vector<Vertex> out;
    for(unsigned i=0;i<idx.size();i+=3) {
        auto a=rep[idx[i]], b=rep[idx[i+1]], c=rep[idx[i+2]];
        if(a==b || b==c || a==c) continue;
        for(unsigned j=0;j<3;j++){
            auto& p=points[rep[idx[i+j]]];
            auto& v=out.emplace_back(input[i+j]);
            std::copy(p.begin(),p.end(),v.position);
        }
    }
    // A peak can disappear even without moving it if the last triangle
    // touching it degenerates. Reject that tier rather than flatten a roof.
    if(keepPeak && std::none_of(out.begin(),out.end(),[&](auto& v){
        return v.position[1]==(*peak)[1];
    }))return {};
    if(out.size()==input.size() || out.size()+input.size()>65535) return {};
    return out;
}
}
