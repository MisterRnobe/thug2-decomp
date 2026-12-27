#pragma once
#include <stddef.h>
#include "geometry.h"

namespace render::mobile {
// One transform and layout per block. Keep material runs in submission order.
class DynamicBatch {
    std::vector<uint8_t> bytes;
    std::vector<uint16_t> indices;
    unsigned count{}, stride{}, colour{}, uv{};
public:
    struct Run { Material material; size_t first, size; };
    std::vector<Run> runs;
    MeshView mesh() const { return {bytes, indices, count, stride, colour, uv}; }
    void clear()
    {
        bytes.clear();
        indices.clear();
        runs.clear();
        count = 0;
    }
    // The adapter validates local indices. Own the data before skinning reuses it.
    bool append(const MeshView& v, const Material& m)
    {
        if (!v.count || v.count > Page::capacity - count || v.strip.size() < 3 ||
            v.stride < 12 || v.count > v.bytes.size() / v.stride)
            return false;
        if (!count) {
            stride = v.stride;
            colour = v.colour;
            uv = v.uv;
        } else if (stride != v.stride || colour != v.colour || uv != v.uv)
            return false;
        if (runs.empty() || runs.back().material != m)
            runs.push_back({m, indices.size(), 0});
        else {
            // Winding restarts at each draw, independent of earlier materials.
            const auto last = indices.back();
            if (runs.back().size & 1) indices.push_back(last);
            indices.push_back(last);
            indices.push_back(count + v.strip.front());
        }
        bytes.insert(bytes.end(), v.bytes.data(), v.bytes.data() + v.count * stride);
        for (auto i : v.strip) indices.push_back(count + i);
        runs.back().size = indices.size() - runs.back().first;
        count += v.count;
        return true;
    }
};
}
