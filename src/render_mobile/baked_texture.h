#pragma once
#include "geometry.h"

namespace render::mobile::bake {
// Little-endian diagnostic pack, generated from the same scene as the game.
constexpr uint32_t magic = 0x314b4254;
struct Header {
    uint64_t key;
    uint32_t width, height;
    float su, sv, bu, bv, gain;
    uint32_t alphaRef, textureAlpha, reserved;
};
static_assert(sizeof(Header) == 48);

inline uint64_t fingerprint(const MeshView& v, uint32_t material, unsigned passes)
{
    uint64_t hash = 14695981039346656037ull;
    auto add = [&](const void* ptr, size_t n) {
        auto bytes = static_cast<const uint8_t*>(ptr);
        for (size_t i = 0; i < n; ++i)
            hash = (hash ^ bytes[i]) * 1099511628211ull;
    };
    add(&material, 4);
    add(&v.count, 4);
    add(&passes, 4);
    for (unsigned i = 0; i < v.count; ++i) {
        auto p = v.bytes.data() + i * v.stride;
        add(p, 12);
        add(p + v.uv, passes * 8);
        add(p + v.colour + 3, 1);
    }
    add(v.strip.data(), v.strip.size_bytes());
    return hash;
}
}
