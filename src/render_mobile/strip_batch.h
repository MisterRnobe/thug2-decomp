#pragma once
#include "geometry.h"

namespace render::mobile {
// Own both streams: skinning and animated colours reuse their scratch space
// before the next mesh reaches the renderer.
class StripBatch {
    std::vector<uint8_t> bytes;
    std::vector<uint16_t> indices;
    unsigned count{}, stride{}, colour{}, uv{};
    Material surface{};

public:
    bool empty() const { return count == 0; }
    const Material& material() const { return surface; }
    MeshView mesh() const { return {bytes, indices, count, stride, colour, uv}; }
    void clear()
    {
        bytes.clear();
        indices.clear();
        count = 0;
    }
    // Inputs have already passed the adapter's index and layout checks.
    bool append(const MeshView& v, const Material& m)
    {
        if (!v.count || v.count > Page::capacity - count || v.strip.size() < 3 ||
            v.stride < 12 || v.count > v.bytes.size() / v.stride)
            return false;
        if (empty()) {
            surface = m;
            stride = v.stride;
            colour = v.colour;
            uv = v.uv;
        } else {
            if (surface != m || stride != v.stride || colour != v.colour || uv != v.uv)
                return false;
            // Duplicate both endpoints. Start every new strip on an even
            // index so face culling agrees with separate draws.
            const auto last = indices.back();
            if (indices.size() & 1) indices.push_back(last);
            indices.push_back(last);
            indices.push_back(count + v.strip.front());
        }
        bytes.insert(bytes.end(), v.bytes.data(), v.bytes.data() + v.count * stride);
        for (auto i : v.strip) indices.push_back(count + i);
        count += v.count;
        return true;
    }
};
} // namespace render::mobile
