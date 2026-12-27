// Build with IPAD_GEOMETRY_CPU_COMPARE. Exercise both client-index paths.
#include "render_mobile/geometry_cpu.h"
#include "render_mobile/scene.h"
#include <algorithm>
#include <cassert>
using namespace render::mobile;

struct Recorder final : Backend {
    std::vector<uint16_t> expected;
    bool direct{};
    unsigned draws{};
    void preload(std::span<Page>) override {}
    bool begin(const View&) override { return true; }
    void draw(unsigned, const Page& page, const Material&, std::span<const uint16_t> data, Range gpu) override {
        assert(!gpu.count);
        assert(std::equal(data.begin(),data.end(),expected.begin(),expected.end()));
        assert((data.data()==page.indices.data()) == direct);
        ++draws;
    }
    void end() override {}
    void reset() override {}
};
int main() {
    for (bool enabled : {false,true}) {
        geometry_cpu::enabled = enabled;
        Recorder recorder;
        Scene scene(recorder);
        uint8_t bytes[4*24]{};
        const uint16_t strip[] = {0,1,2,3};
        const MeshView input{bytes,strip,4,24,12,16};
        const Scene::Entry *a{}, *b{}, *c{};
        assert(scene.prepare(1,{},input,&a));
        assert(scene.enqueue(*a,{},{}));
        // Grow the page while indices for a are pending.
        assert(scene.prepare(2,{},input,&b));
        assert(scene.prepare(3,{},input,&c));
        assert(scene.enqueue(*b,{},{}));
        recorder.direct = enabled;
        recorder.expected = {0,1,2,2,1,3,4,5,6,6,5,7};
        scene.finish();
        recorder.direct = false;
        assert(scene.enqueue(*a,{},{}));
        assert(scene.enqueue(*c,{},{}));
        assert(scene.enqueue(*b,{},{}));
        recorder.expected = {0,1,2,2,1,3,8,9,10,10,9,11,4,5,6,6,5,7};
        scene.finish();
        assert(scene.enqueue(*a,{},{}));
        assert(scene.enqueue(*b,{},{}));
        assert(scene.enqueue(*a,{},{}));
        recorder.expected = {0,1,2,2,1,3,4,5,6,6,5,7,0,1,2,2,1,3};
        scene.finish();
        assert(recorder.draws == 3);
    }
}
