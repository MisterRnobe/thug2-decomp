#include "render_mobile/mobile_range.h"
#include "base/maths/matrix_neon.h"
#include <cassert>
#include <random>

int main()
{
    using namespace render::mobile_range;
    const std::array<float, 3> camera{100, 0, 0};
    assert(!outside(camera, {2000, 0, 0}, 0));
    metres = 35;
    assert(outside(camera, {2000, 0, 0}, 0));
    assert(!outside(camera, {2000, 0, 0}, 600));
    assert(outside(camera, {100, 1000, 1000}, 0));
    metres = 0;
    assert(!outside(camera, {10000, 0, 0}, 0));
    assert(rejected == 2);

    std::mt19937 gen(731);
    std::uniform_real_distribution<float> next(-100, 100);
    for (int test = 0; test < 10000; ++test) {
        std::array<float, 16> a, b, expected;
        for (auto& x : a)
            x = next(gen);
        for (auto& x : b)
            x = next(gen);
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++) {
                float p = a[4 * i] * b[j] + a[4 * i + 1] * b[4 + j];
                float q = a[4 * i + 2] * b[8 + j], r = a[4 * i + 3] * b[12 + j];
                expected[4 * i + j] = (i == 0 || i == 3) ? p + (q + r) : (p + q) + r;
            }
        auto left = a;
        maths::multiply_neon(left.data(), left.data(), b.data());
        assert(left == expected);
        maths::multiply_neon(b.data(), a.data(), b.data());
        assert(b == expected);
    }
}
