#include "render_mobile/dynamic_batch.h"
#include <cassert>
#include <algorithm>
using namespace render::mobile;

int main()
{
    DynamicBatch batch;
    Material a{}, b{};
    b.texture = 1;
    uint8_t bytes[128]{42};
    uint16_t indices[]{0, 1, 2, 3};
    MeshView tri{bytes, {indices, 3}, 3, 24, 12, 16};
    MeshView quad{bytes, indices, 4, 24, 12, 16};
    assert(batch.append(tri, a));
    bytes[0] = 9;
    assert(batch.append(tri, b));
    assert(batch.append(quad, b));
    assert(batch.append(tri, b));
    assert(batch.append(tri, a));
    assert(batch.runs.size() == 3 && batch.runs[1].first == 3 && batch.runs[1].size == 15);
    indices[0] = 1;
    auto packed = batch.mesh();
    assert(packed.bytes.size() == 16*24 && packed.bytes[0] == 42 && packed.bytes[72] == 9);
    const uint16_t expected[]{0,1,2, 3,4,5,5,5,6,6,7,8,9,9,10,10,11,12, 13,14,15};
    assert(std::ranges::equal(packed.strip, expected));
    tri.stride = 28;
    assert(!batch.append(tri, a) && batch.mesh().count == 16);
    batch.clear();
    std::vector<uint8_t> large(Page::capacity * 28);
    assert(batch.append({large, tri.strip, Page::capacity, 28, 12, 16}, a));
    assert(!batch.append(tri, a));
    batch.clear();
    assert(batch.append(tri, a) && batch.runs.size() == 1);
}
