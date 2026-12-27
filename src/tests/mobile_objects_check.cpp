#include "render_mobile/object_submission.h"
#include "render_mobile/skin_neon.h"
#include <cassert>
#include <cstdio>
#include <random>

using namespace render::mobile;
using Matrix = std::array<float, 16>;

template<class Output>
void check(std::span<const uint8_t> bytes, unsigned n, std::span<Matrix> bones, bool expected)
{
    std::vector<Output> reference(bytes.size() / sizeof(SkinSource)), result(reference.size());
    const bool ok = skin(bytes, n, bones, std::span(reference));
    assert(ok == expected);
    assert(skin_neon(bytes, n, bones, std::span(result)) == ok);
    if (ok)
        assert(!std::memcmp(reference.data(), result.data(), result.size() * sizeof(Output)));
}

int main()
{
    CheckedStrip cache;
    uint16_t indices[]{0, 1, 2, 4};
    assert(cache.valid(indices, 5, 1));
    assert(cache.valid(std::span(indices).first(3), 5, 1));
    assert(!cache.valid(indices, 4, 1));
    assert(cache.valid(std::span(indices).first(3), 3, 1));
    assert(!cache.valid(indices, 3, 1));
    indices[2] = 9;
    assert(!cache.valid(indices, 5, 2));
    assert(cache.valid(indices, 10, 2));
    assert(!cache.valid(indices, 5, 0));

    std::mt19937 rng(881);
    auto value = [&] { return (int(rng() % 20001) - 10000) / 197.f; };
    std::array<Matrix, 32> bones{};
    std::vector<uint8_t> storage(1 + 256 * sizeof(SkinSource));
    auto bytes = std::span(storage).subspan(1);
    for (unsigned round = 0; round < 120; ++round) {
        const unsigned n = 1 + round % 3;
        for (auto& m : bones) {
            for (float& x : m) x = value();
            m[3] = m[7] = m[11] = 0;
            m[15] = 1;
        }
        for (unsigned i = 0; i < 256; ++i) {
            SkinSource v{};
            for (auto& x : v.position) x = value();
            for (auto& x : v.uv) x = value();
            for (auto& b : v.bones) b = rng() % bones.size();
            v.bgra = rng();
            v.weights[0] = i % 4 ? .35f : 1.f;
            v.weights[1] = .65f;
            if (i % 2) {
                v.weights[1] = .4f;
                v.weights[2] = .25f;
            } else v.bones[2] = 255;
            if (i == 255) v.bones[0] = 0;
            std::memcpy(bytes.data() + i * sizeof v, &v, sizeof v);
        }
        for (float w : {1.f, 1.75f, 0.f}) {
            bones[0][15] = w;
            check<Vertex>(bytes, n, bones, w != 0);
            check<LayerVertex>(bytes, n, bones, w != 0);
        }
        bones[0][15] = 1;
        bytes[offsetof(SkinSource, bones)] = 255;
        check<Vertex>(bytes, n, bones, false);
    }
    std::puts("Index validation and 120 sets of 256 vertices passed for both layouts");
}
