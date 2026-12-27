#include "render_mobile/scene.h"
#include "render_mobile/boston.h"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace render::mobile;
struct Check: Backend {
    unsigned calls{}, indices{};
    void preload(std::span<Page>) override {}
    bool begin(const View&) override { return true; }
    void end() override {}
    void reset() override {}
    void draw(unsigned, const Page& p,const Material&,std::span<const uint16_t> idx,Range) override {
        for(auto i:idx) assert(i<p.vertex_count());
        ++calls; indices+=idx.size();
    }
};
int main(int argc,char** argv){
    assert(argc==2);
    std::ifstream file(argv[1],std::ios::binary);
    boston::Header h{};
    file.read((char*)&h,sizeof h);
    assert(file && h.tag==boston::magic && h.vertices<=260000 && h.records<=5000);
    std::vector<boston::Record> rows(h.records);
    std::vector<Vertex> vertices(h.vertices);
    file.read((char*)rows.data(),sizeof(rows[0])*rows.size());
    file.read((char*)vertices.data(),sizeof(Vertex)*vertices.size());
    assert(file);
    Check gpu;
    Scene scene(gpu);
    std::vector<Scene::Entry> entries;
    unsigned cursor=0;
    for(auto r:rows){
        assert(r.first==cursor && r.first<h.vertices && r.count+r.lod<=h.vertices-r.first);
        assert(r.lod<r.count && r.count%3==0 && r.lod%3==0);
        auto pair=std::span(vertices).subspan(r.first,r.count+r.lod);
        assert(scene.import_triangles(pair,entries.emplace_back()));
        cursor+=pair.size();
        // Atlas coordinates identify each original corner unambiguously.
        unsigned src=0;
        for(auto& v:pair.subspan(r.count)){
            while(src<r.count && (v.uv[0]!=pair[src].uv[0] || v.uv[1]!=pair[src].uv[1])) ++src;
            assert(src<r.count && v.bgra==pair[src].bgra);
            float distance2=0;
            for(int j=0;j<3;j++){
                float d=v.position[j]-pair[src].position[j];
                distance2+=d*d;
            }
            assert(distance2<=64.f);
            ++src;
        }
    }
    assert(cursor==h.vertices);
    scene.preload();
    unsigned calls=0;
    for(bool reduced:{false,true}){
        gpu.indices=gpu.calls=0;
        unsigned expected=0;
        for(unsigned i=0;i<rows.size();++i){
            auto e=entries[i];
            auto r=rows[i];
            e.range.count=r.count;
            if(reduced && r.lod){
                e.range.first+=r.count;
                e.range.count=r.lod;
            }
            expected+=e.range.count;
            assert(scene.enqueue(e,Material{},View{}));
        }
        scene.finish();
        assert(gpu.indices==expected);
        if(reduced) assert(gpu.calls==calls);
        calls=gpu.calls;
        std::cout<<gpu.calls<<" same-material calls, "<<gpu.indices/3<<" triangles\n";
    }
}
