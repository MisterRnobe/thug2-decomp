#include "render_mobile/node_range.h"
#include <cassert>
#include <random>

using namespace render::mobile;
namespace range = render::mobile_range;

int main()
{
    std::mt19937 rng(43);
    std::uniform_real_distribution<float> coord(-5000, 5000);
    Visibility tree;
    NodeRange cache;
    for (unsigned count : {0, 1, 8, 9, 15, 4097, 0}) {
        std::vector<Bounds> bounds(count);
        for (auto& b : bounds)
            b = {{coord(rng), coord(rng), coord(rng)}, std::abs(coord(rng)) / 5};
        tree.build(bounds);
        cache.build(tree);
        for (unsigned metres : {1, 35, 60, 100}) {
            range::metres = metres;
            for (int step = 0; step < 100; ++step) {
                std::array<float, 3> camera{coord(rng), coord(rng), coord(rng)};
                cache.update(camera);
                unsigned index = 0;
                tree.visit_indexed([&](const Bounds& b, unsigned, unsigned i) {
                    assert(i == index++);
                    const auto mask = cache.outside[i];
                    assert(mask == 1 || (mask != 0) == range::outside(camera, b.centre, b.radius));
                    return true;
                }, [](unsigned) {});
                assert((index + 3u) / 4 * 4 == cache.outside.size());
            }
        }
    }
    // A one-element leaf has an outward margin of one inch.
    std::array<Bounds,1> boundary{{{{0,0,0}, 4}}};
    tree.build(boundary);
    cache.build(tree);
    range::metres = 60;
    cache.update({60.f * (100.f/2.54f) + 5.f, 0, 0});
    assert(cache.outside[0] == 1);
}
