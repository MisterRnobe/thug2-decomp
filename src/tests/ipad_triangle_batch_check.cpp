#include "render_mobile/gles/triangle_batch.h"
#include <cassert>

int main()
{
    using Batch = render::gles::TriangleBatch;
    using Shape = Batch::Shape;
    Batch batch{};
    uint8_t vertices[] = {0, 1, 2, 3, 4, 5};
    uint16_t indices[] = {5, 4, 3, 2};
    assert(batch.append(Shape::strip, 3, vertices, 1, nullptr, 0, 5));
    assert(batch.append(Shape::fan, 2, vertices, 1, indices, 2, 4));
    assert(batch.append(Shape::list, 2, vertices, 1, nullptr, 0, 6));
    vertices[0] = 100;
    const uint8_t expected[] = {0, 1, 2, 2, 1, 3, 2, 3, 4, 5, 4, 3, 5, 3, 2, 0, 1, 2, 3, 4, 5};
    assert(!batch.append(Shape::fan, 2, vertices, 1, indices, 3, 3));
    assert(batch.count == sizeof(expected));
    assert(!std::memcmp(batch.bytes.data(), expected, sizeof(expected)));
    batch.count = 0;
    // A sprite and a glyph use the same stream layout but different corner order.
    uint8_t quad[4 * 28]{};
    const uint16_t sprite[] = {0, 1, 2, 1, 3, 2};
    const uint16_t glyph[] = {0, 1, 2, 0, 2, 3};
    for (unsigned i = 0; i < 4; ++i)
        quad[28 * i + 16] = i;
    assert(batch.append(Shape::list, 2, quad, 28, sprite, 0, 4));
    assert(batch.append(Shape::list, 2, quad, 28, glyph, 0, 4));
    assert(batch.count == 12);
    for (unsigned i = 0; i < 6; ++i) {
        assert(batch.bytes[28 * i + 16] == sprite[i]);
        assert(batch.bytes[28 * (6 + i) + 16] == glyph[i]);
    }
    batch.count = 0;
    uint8_t wide[3 * 64]{};
    for (unsigned i = 0; i < 170; ++i)
        assert(batch.append(Shape::list, 1, wide, 64, nullptr, 0, 3));
    assert(!batch.append(Shape::list, 1, wide, 64, nullptr, 0, 3));
    assert(batch.count == 510);
}
