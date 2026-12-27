// Run both builds against the same ordered triangle sequence.
#include "render_mobile/scene.h"
#include <algorithm>
#include <cassert>
using namespace render::mobile;

struct Recorder final : Backend {
    std::vector<uint16_t> block;
    unsigned uploads{}, draws{}, ends{};
    void preload(std::span<Page>) override {}
    bool begin(const View&) override { return true; }
#ifdef IPAD_RING_EBO
    void upload_indices(std::span<const uint16_t> data) override {
        assert(block.empty());
        block.assign(data.begin(), data.end());
        ++uploads;
    }
#endif
    void draw(unsigned page, const Page&, const Material& m, std::span<const uint16_t> data, Range r) override {
        const unsigned i = draws++ % 3;
        assert(page == (i==2));
        assert(m.texture == (i==1 ? 2u : 1u));
        constexpr uint16_t expected[] = {4,5,6,6,5,7,0,1,2,2,1,3,4,5,6,6,5,7,0,1,2,2,1,3};
        const unsigned offset = i ? 6*(i+1) : 0;
        assert(data.size() == (i ? 6 : 12));
        assert(std::equal(data.begin(),data.end(),expected+offset));
#ifdef IPAD_RING_EBO
        assert(block.size()==24 && r.first==offset && r.count==data.size());
        assert(std::equal(data.begin(),data.end(),block.begin()+offset));
#else
        assert(!r.count);
#endif
    }
    void end() override { block.clear(); ++ends; }
    void reset() override {}
};
int main() {
    Recorder driver;
    Scene scene(driver);
    std::vector<uint8_t> bytes(65531*24);
    const uint16_t strip[] = {0,1,2,3};
    const Scene::Entry *a{}, *b{}, *c{};
    assert(scene.prepare(1,{}, {bytes,strip,4,24,12,16},&a));
    assert(scene.prepare(2,{}, {bytes,strip,65531,24,12,16},&b));
    assert(scene.prepare(3,{}, {bytes,strip,4,24,12,16},&c));
    for (unsigned i=0;i<70;++i) {
        assert(scene.enqueue(*b,Material{1},{}));
        assert(scene.enqueue(*a,Material{1},{}));
        assert(scene.enqueue(*b,Material{2},{}));
        assert(scene.enqueue(*c,Material{1},{}));
        scene.finish();
        scene.finish();
    }
    scene.reset();
    assert(driver.draws==210 && driver.ends==70);
#ifdef IPAD_RING_EBO
    assert(driver.uploads==70);
#endif
}
