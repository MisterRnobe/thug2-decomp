#include "render_mobile/sectors.h"
#include <cassert>
#include <limits>
using namespace render::mobile;
struct Recorder final : Backend {
    std::vector<uint16_t> expected;
    unsigned draws{};
    void preload(std::span<Page>) override {}
    bool begin(const View&) override { return true; }
    void end() override {}
    void reset() override {}
    void draw(unsigned page,const Page&,const Material&,std::span<const uint16_t> data,Range gpu) override {
        assert(!gpu.count && !page);
        assert(std::equal(data.begin(),data.end(),expected.begin(),expected.end()));
        ++draws;
    }
};
int main() {
    sectors::Cell cell{};
    assert(sectors::locate({-1,0,640},16,cell));
    assert((cell==sectors::Cell{-1,0,1}));
    assert(!sectors::locate({0,0,0},0,cell));
    assert(!sectors::locate({0,0,std::numeric_limits<float>::infinity()},16,cell));
    sectors::Group group;
    group.members={{0,{},2},{1,{},2},{2,{},2}};
    unsigned extra{};
    unsigned char mask[]={1,0,1};
    assert(sectors::selection(group,mask,0,extra)==2 && extra==2);
    assert(!sectors::selection(group,mask,2,extra));
    group.members[1].faces=3;
    assert(!sectors::selection(group,mask,0,extra));
    mask[1]=2;
    assert(!sectors::selection(group,mask,0,extra));
    mask[1]=1;
    assert(sectors::selection(group,mask,0,extra)==3 && !extra);
    Recorder r;
    Scene scene(r);
    const uint16_t strip[]={0,1,2,3};
    uint8_t bytes[96]{};
    const MeshView input{bytes,strip,4,24,12,16};
    const Scene::Entry *a{}, *b{}, *c{};
    assert(scene.prepare(1,{},input,&a));
    assert(scene.prepare(2,{},input,&b));
    assert(scene.prepare(3,{},input,&c));
    for (auto e : {b,a}) {
        auto indices=scene.indices(*e);
        group.indices.insert(group.indices.end(),indices.begin(),indices.end());
    }
    auto batch=*b;
    batch.sector=&group.indices;
    r.expected={8,9,10,10,9,11,4,5,6,6,5,7,0,1,2,2,1,3,8,9,10,10,9,11};
    assert(scene.enqueue(*c,{},{}));
    assert(scene.enqueue(batch,{},{}));
    assert(scene.enqueue(*c,{},{}));
    scene.finish();
    assert(r.draws==1);
}
