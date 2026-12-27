#pragma once
#include <cstdint>
#include <span>

namespace render::mobile {
inline uint64_t pvrtcKey(uint32_t format, uint32_t side, std::span<const uint8_t> bytes)
{
    uint64_t hash = 14695981039346656037ULL ^ ((uint64_t(format) << 32) | side);
    for (auto byte : bytes)
        hash = (hash ^ byte) * 1099511628211ULL;
    return hash;
}
}
