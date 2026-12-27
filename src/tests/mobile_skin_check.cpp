#include "render_mobile/compact_skin.h"
#include <cassert>
using namespace render::mobile;
int main()
{
    using Matrix = std::array<float, 16>;
    std::array<Matrix, 3> bones{};
    for (unsigned i = 0; i < 3; i++) {
        auto& m = bones[i];
        m[0] = m[5] = m[10] = m[15] = 1;
        m[12 + i] = 4;
    }
    SkinSource source{{1, 2, 3}, {}, 0x12345678, {0.25f, 0.5f}, {0, 1, 2}, {0.25f, 0.25f, 0.5f}};
    std::array<uint8_t, sizeof(source) + 1> bytes;
    Vertex v{};
    auto apply = [&](unsigned influences) {
        std::memcpy(bytes.data() + 1, &source, sizeof source);
        return skin({bytes.data() + 1, sizeof source}, influences, std::span<Matrix>(bones), {&v, 1});
    };
    assert(apply(1) && v.position[0] == 5 && v.position[2] == 3);
    assert(v.bgra == source.bgra && v.uv[0] == 0.25f && v.uv[1] == 0.5f);
    assert(apply(3) && v.position[0] == 2 && v.position[1] == 3 && v.position[2] == 5);
    LayerVertex layered{};
    source.uv[2] = 0.125f;
    source.uv[7] = 0.875f;
    std::memcpy(bytes.data() + 1, &source, sizeof source);
    assert(skin({bytes.data() + 1, sizeof source}, 3, std::span<Matrix>(bones), std::span(&layered, 1)));
    assert(layered.uv[2] == source.uv[2] && layered.uv[7] == source.uv[7]);
    assert(layered.bgra == v.bgra && layered.position[2] == v.position[2]);
    // A deep copy has no references back into the old mesh. The compatibility
    // renderer must recover normals and every active UV set from that copy.
    for (unsigned sets = 1; sets <= 4; ++sets) {
        constexpr unsigned count = 11;
        std::array<SkinSource, count> inputs{};
        assert(compact_skin::size(count, sets) == count * (sets == 1 ? 52 : 76));
        std::vector<uint8_t> block(compact_skin::allocation(count, sets) + 2, 0xab);
        for (unsigned i = 0; i < count; ++i) {
            auto& src = inputs[i];
            src = source;
            src.position[1] = float(i);
            src.normal[0] = 0.25f * i;
            src.normal[2] = 1.f;
            for (unsigned k = 0; k < 8; ++k)
                src.uv[k] = k < 2 * sets ? float(i * 8 + k) : 0.f;
            compact_skin::store(block.data() + 1, count, sets, i, reinterpret_cast<const uint8_t*>(&src));
        }
        const auto copy = block;
        block.clear();
        assert(copy.front() == 0xab && copy.back() == 0xab);
        for (unsigned i = 0; i < count; ++i) {
            auto restored = compact_skin::restore<SkinSource>(copy.data()+1, count, sets, i);
            assert(!std::memcmp(&restored, &inputs[i], sizeof restored));
        }
#ifdef IPAD_SKIN_COMPARE
        assert(!std::memcmp(copy.data()+1+compact_skin::size(count, sets), inputs.data(), sizeof inputs));
#endif
    }
    source.weights[1] = 0.75f;
    source.weights[2] = 0;
    source.bones[2] = 255;
    assert(apply(2) && v.position[1] == 5);
    assert(apply(3) && v.position[1] == 5);
    source.bones[1] = 255;
    assert(!apply(2));
    source.weights[0] = 1;
    assert(apply(3) && v.position[0] == 5);
    assert(!apply(0) && !apply(4));
    assert(!skin({}, 1, std::span<Matrix>(bones), {&v, 1}));
}
