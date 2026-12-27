#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace render::gles {
// Small draws can share a client array even if the original VBOs differ.
// Copy immediately since the game may rewrite a stream before the next draw.
struct TriangleBatch {
    enum class Shape { list, strip, fan };
    alignas(16) std::array<uint8_t, 32768> bytes;
    unsigned count{};

    bool append(Shape shape, unsigned triangles, const uint8_t* src, unsigned stride, const void* indices,
                unsigned first, unsigned vertices)
    {
        if (!triangles || triangles > 32 || !stride || stride > 64 || count + 3 * triangles > bytes.size() / stride)
            return false;
        auto* dst = bytes.data() + count * stride;
        auto copy = [&](unsigned i) {
            if (indices) {
                uint16_t index;
                std::memcpy(&index, static_cast<const uint8_t*>(indices) + 2 * i, sizeof(index));
                i = index;
            }
            if (i < first || i - first >= vertices)
                return false;
            std::memcpy(dst, src + size_t(i) * stride, stride);
            dst += stride;
            return true;
        };
        for (unsigned t = 0; t < triangles; ++t) {
            const unsigned start = shape == Shape::list ? 3 * t : t;
            const bool reverse = shape == Shape::strip && (t & 1);
            if (!copy(shape == Shape::fan ? 0 : start + reverse) || !copy(start + 1 - reverse) || !copy(start + 2))
                return false;
        }
        count += 3 * triangles;
        return true;
    }
};
} // namespace render::gles
