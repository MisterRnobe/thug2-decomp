#include "render_mobile/world_atlas.h"
#include "render_mobile/scene.h"
#include <cassert>
#include <limits>
using namespace render::mobile;
using namespace render::mobile::world_atlas;

struct Driver : Backend {
    int draws{};
    void preload(std::span<Page>) override {}
    bool begin(const View&) override { return true; }
    void end() override {}
    void reset() override {}
    void draw(unsigned page,const Page& data,const Material&,std::span<const uint16_t> strip,Range) override {
        assert(page==(draws==1 ? 8u : 0u));
        assert(strip.size()==(draws==1 ? 12 : 6));
        for (auto index:strip) assert(index<data.vertex_count());
        ++draws;
    }
};
int main() {
    float offset;
    assert(origin(-1.f,0.f,128,true,offset) && offset==-1);
    assert(periods(-1.25f,1.9f,128,true,offset)==4 && offset==-2);
    assert(periods(-1.f,1.f,128,true,offset)==2 && offset==-1);
    assert(!periods(0,4.1f,128,true,offset));
    assert(!periods(0,2,128,false,offset));
    assert(!periods(0,INFINITY,128,true,offset));
    assert(!origin(-1.f,0.f,128,false,offset));
    assert(!origin(0.f,1.5f,128,true,offset));
    assert(!origin(0,std::numeric_limits<float>::infinity(),128,true,offset));
    assert(border(-1,4,true)==3 && border(4,4,true)==0);
    assert(border(-1,4,false)==0 && border(4,4,false)==3);
    Layout layout;
    Rect r{};
    assert(!layout.place(side,1,r));
    for (int i=0;i<4;i++) {
        assert(layout.place(508,508,r));
        assert(r.x==pad+512*(i%2) && r.y==pad+512*(i/2));
    }
    assert(!layout.place(1,1,r));
    Driver driver;
    Scene scene(driver);
    const uint16_t indices[]={0,1,2,3};
    uint8_t bytes[96]{};
    MeshView m{bytes,indices,4,24,12,16};
    for (unsigned cycle=0;cycle<2;++cycle) {
        const Scene::Entry *a{}, *b{};
        Scene::Entry x{},y{};
        assert(scene.prepare(1,{},m,&a));
        assert(scene.append_atlas(m,{},x).size()==4);
        assert(scene.prepare(2,{},m,&b));
        assert(scene.append_atlas(m,{},y).size()==4);
        driver.draws=0;
        for (auto e : std::initializer_list<const Scene::Entry*>{a,&x,&y,b})
            assert(scene.enqueue(*e,{},{}));
        scene.reset();
        assert(driver.draws==3);
    }
}
