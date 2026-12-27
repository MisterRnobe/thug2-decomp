#include "render_mobile/mobile_particles.h"
#include <cassert>

int main()
{
    using namespace render::mobile_particles;
    assert(!quad_indices(0) && !quad_indices(16385));
    const auto* indices = quad_indices(16384);
    constexpr unsigned corners[] = {0, 1, 2, 2, 3, 0};
    for (unsigned q = 0; q < 16384; ++q)
        for (unsigned i = 0; i < 6; ++i)
            assert(indices[6 * q + i] == 4 * q + corners[i]);
    assert(quad_indices(2) == indices);

    const std::array<float, 3> camera{10, 0, 0};
    assert(scale(camera, 10, 0, 0, 0, 0) == 1);
    assert(scale(camera, 10, 0, 0, 10, 10) == 0);
    assert(scale(camera, 10, 100, 0, 1, 1) == 1);
    float previous = 0;
    for (int i = 1; i <= 240; ++i) {
        const float factor = scale(camera, 10, 0, i, 50, 50);
        assert(previous <= factor && factor <= 1);
        previous = factor;
    }
    assert(previous == 1);
    assert(divisor() == 1);
    mode = Mode::full;
    assert(divisor() == 1);
    assert(scale(camera, 10, 0, 1, 50, 50) == 1);
    assert(sprites == 244 && oversized == 241);
    mode = Mode::half;
    assert(divisor() == 2);
    assert(scale(camera, 10, 0, 1, 50, 50) == 1);
    assert(sprites == 245 && oversized == 242);
    mode = Mode::quarter;
    assert(divisor() == 4);
    assert(scale(camera, 10, 0, 1, 50, 50) == 1);
    assert(sprites == 246 && oversized == 243);
    mode = Mode::off;
    assert(divisor() == 1);
}
