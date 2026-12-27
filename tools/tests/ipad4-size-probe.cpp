#include "render_mobile/scene.h"
#include <cassert>
using namespace render::mobile;

struct Driver : Backend {
    unsigned calls{};
    void preload(std::span<Page>) override {}
    bool begin(const View&) override { return true; }
    void draw(unsigned,const Page&,const Material&,std::span<const uint16_t>,Range) override { ++calls; }
    void end() override {}
    void reset() override {}
};
int main()
{
    Driver driver;
    Scene scene(driver);
    View view{};
    view.width = 2048;
    view.height = 1536;
    for (unsigned i=0;i<16;i+=5)
        view.world[i]=view.view[i]=view.projection[i]=1;
    auto submit = [&](int id, float width, unsigned texture) {
        Vertex vertices[3]{};
        vertices[1].position[0]=width/1024.f;
        vertices[2].position[1]=1.f/768;
        uint16_t indices[]{0,1,2};
        MeshView mesh{{reinterpret_cast<const uint8_t*>(vertices),sizeof(vertices)},indices,3,sizeof(Vertex),12,16};
        assert(scene.submit(id,{},mesh,Material{texture},view));
    };
    submit(1,1,1);
    submit(2,32,1);
    submit(3,2,2);
    submit(4,1,2);
    scene.finish();
    const auto& s=size_probe::current;
    assert(s.total.calls==driver.calls && driver.calls==2 && s.total.meshes==4);
    assert(s.below[0].meshes==2 && !s.below[0].calls);
    assert(s.below[1].triangles==3 && s.below[1].calls==1);
    assert(s.below[4].calls==1);
    size_probe::Projection projection;
    Vertex points[2]{};
    points[1].position[0]=1;
    points[1].position[2]=1;
    view.projection[11]=1;
    projection.begin(view);
    assert(projection.pixels(size_probe::Box(points))==1024);
    points[0].position[2]=-1;
    assert(std::isinf(projection.pixels(size_probe::Box(points))));
    points[0].position[2]=NAN;
    assert(std::isinf(projection.pixels(size_probe::Box(points))));
}
