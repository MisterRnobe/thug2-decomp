#include "render_mobile/strip_batch.h"
#include "render_mobile/static_strip.h"
#include <algorithm>
#include <cassert>
#include <numeric>
using namespace render::mobile;

using Faces = std::vector<std::array<unsigned, 3>>;
static void expand(Faces& out, std::span<const uint16_t> strip, unsigned base)
{
    for (size_t i = 2; i < strip.size(); ++i) {
        unsigned a = strip[i-2], b = strip[i-1], c = strip[i];
        if (a == b || a == c || b == c) continue;
        if (i & 1) std::swap(a, b);
        out.push_back({base+a, base+b, base+c});
    }
}
int main()
{
    for (unsigned sets = 1; sets <= 4; ++sets) {
        const unsigned stride = 28 + sets * 8;
        std::vector<uint8_t> source(7 * stride), scratch;
        std::iota(source.begin(), source.end(), uint8_t(0));
        MeshView v{source, {}, 7, stride, 24, 28};
        assert(omit_normal(v, scratch));
        assert(v.stride == stride - 12 && v.colour == 12 && v.uv == 16);
        assert(v.bytes.size() == v.count * v.stride);
        for (unsigned i = 0; i < v.count; ++i) {
            const auto* in = source.data() + stride * i;
            const auto* out = v.bytes.data() + v.stride * i;
            assert(std::equal(in, in + 12, out));
            assert(std::equal(in + 24, in + stride, out + 12));
        }
        assert(!omit_normal(v, scratch));
        MeshView truncated{source, {}, 8, stride, 24, 28};
        assert(!omit_normal(truncated, scratch));
    }
    StripBatch batch;
    Material m{};
    Faces expected, actual;
    std::vector<uint8_t> data(32 * 24);
    std::vector<uint8_t> expectedBytes;
    unsigned base = 0;
    for (unsigned n = 3; n <= 32; ++n) {
        std::fill(data.begin(), data.end(), uint8_t(n));
        std::vector<uint16_t> indices(n);
        std::iota(indices.rbegin(), indices.rend(), 0);
        if (n % 3 == 0 && n > 6) indices[4] = indices[3];
        MeshView mesh{data, indices, n, 24, 12, 16};
        assert(batch.append(mesh, m));
        expand(expected, indices, base);
        expectedBytes.insert(expectedBytes.end(), data.begin(), data.begin() + n * 24);
        base += n;
        Material other = m;
        other.writeDepth = false;
        assert(!batch.append(mesh, other));
        mesh.uv = 12;
        assert(!batch.append(mesh, m));
    }
    expand(actual, batch.mesh().strip, 0);
    assert(expected == actual && batch.mesh().count == base);
    assert(std::ranges::equal(expectedBytes, batch.mesh().bytes));
    batch.clear();
    assert(batch.empty());
    data.resize(24 * Page::capacity);
    uint16_t indices[] = {0, 1, 65534};
    MeshView full{data, indices, Page::capacity, 24, 12, 16};
    assert(batch.append(full, m));
    assert(!batch.append(full, m));
    assert(batch.mesh().strip.size() == 3);

    StaticStrips level;
    level.slices.resize(5);
    uint16_t seq[] = {0, 1, 2, 3};
    for (unsigned i = 0; i < 5; ++i) {
        unsigned size = 3 + i % 2;
        MeshView v{data, {seq, size}, size, 24, 12, 16};
        assert(level.add(i, v, {}, i == 0 || i == 4));
    }
    // All visibility masks, including a hole between visible neighbours.
    for (unsigned mask = 1; mask < 32; ++mask) {
        StaticSlice run{};
        expected.clear();
        actual.clear();
        for (unsigned i = 0; i < 5; ++i) {
            if (!(mask & (1u << i))) continue;
            auto next = level.slices[i];
            expand(expected, next.mesh().strip, 0);
            if (!run.extend(next)) {
                if (run.page) expand(actual, run.mesh().strip, 0);
                run = next;
            }
        }
        expand(actual, run.mesh().strip, 0);
        assert(expected == actual);
    }
    auto run = level.slices[0];
    assert(!run.extend(level.slices[2]));
    assert(run.extend(level.slices[1]));
    assert(!run.extend(level.slices[0]));
    assert(run.extend(level.slices[2]));
    assert(run.extend(level.slices[3]));
    assert(!run.extend(level.slices[4]));

    // Compare ordered, oriented faces with separate draws, including multiple
    // gaps, odd lengths, and the transition between two vertex pages.
    level.slices.resize(10);
    for (unsigned i = 5; i < 10; ++i) {
        unsigned size = 3 + i % 2;
        assert(level.add(i, {data, {seq, size}, size, 24, 12, 16}, {}, false));
    }
    VisibleStrips visible;
    for (unsigned mask = 1; mask < 1024; ++mask) {
        run = {};
        expected.clear();
        actual.clear();
        auto flush = [&] {
            if (run.page) expand(actual, visible.finish(run).strip, 0);
            visible.indices.clear();
        };
        for (unsigned i = 0; i < 10; ++i) {
            if (!(mask & (1u << i))) continue;
            const auto& next = level.slices[i];
            expand(expected, next.mesh().strip, 0);
            if (run.extend(next) || visible.bridge(run, next)) continue;
            flush();
            run = next;
        }
        flush();
        assert(expected == actual);
    }
    run = level.slices[3];
    assert(!visible.bridge(run, level.slices[0]));
    assert(!visible.bridge(run, level.slices[4]));
    assert(visible.indices.empty());
}
