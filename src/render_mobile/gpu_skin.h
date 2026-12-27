#pragma once
#include "compact_skin.h"

namespace render::mobile::gpu_skin {
using Input = compact_skin::Record<2>;
// Uniforms persist per linked program. A shorter matching prefix needs no write.
struct UniformCache {
    float rows[480]{};
    unsigned valid{};
    bool update(const float* data, unsigned count)
    {
        const auto bytes = count * 12 * sizeof(float);
        if (valid >= count && !std::memcmp(data, rows, bytes)) return false;
        std::memcpy(rows, data, bytes);
        valid = count;
        return true;
    }
};
struct Palette {
    uint8_t ids[40]{};
    unsigned count{};
    bool pack(std::span<const uint8_t> bytes, unsigned stride, unsigned influences, std::vector<Input>& out)
    {
        if ((stride != 40 && stride != 64) || bytes.empty() || bytes.size()%stride ||
            influences < 1 || influences > 3) return false;
        uint8_t lookup[256]{};
        count = 0;
        out.resize(bytes.size()/stride);
        for (auto& v : out) {
            std::memcpy(&v, bytes.data(), 24);
            std::memcpy(v.bones, bytes.data()+stride-16, 4);
            std::memcpy(v.weights, bytes.data()+stride-12, 12);
            bytes = bytes.subspan(stride);
            const unsigned n = v.weights[0] == 1.f ? 1 : influences;
            if (n == 1) v.weights[0] = 1.f;
            for (unsigned j=0; j<3; ++j) {
                if (j >= n || (j == 2 && !v.weights[j])) {
                    v.weights[j] = 0;
                    v.bones[j] = 0;
                    continue;
                }
                auto& slot = lookup[v.bones[j]];
                if (!slot) {
                    if (count == 40) return false;
                    ids[count++] = v.bones[j];
                    slot = count;
                }
                v.bones[j] = (slot-1)*3;
            }
        }
        return true;
    }
    template<class Matrix>
    bool rows(std::span<Matrix> matrices, float (&result)[480]) const
    {
        for (unsigned i=0; i<count; ++i) {
            if (ids[i] >= matrices.size()) return false;
            const auto* m = matrices[ids[i]].data();
            if (m[3] || m[7] || m[11] || m[15] != 1.f) return false;
            for (unsigned k=0; k<3; ++k)
                for (unsigned j=0; j<4; ++j)
                    result[i*12+k*4+j] = m[j*4+k];
        }
        return true;
    }
};
}
