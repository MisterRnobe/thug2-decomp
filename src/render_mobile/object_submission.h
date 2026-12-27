#pragma once
#include <cstdint>
#include <span>

namespace render::mobile {
#ifdef IPAD_OBJECT_COMPARE
inline bool optimizeObjects = false;
#else
inline constexpr bool optimizeObjects = true;
#endif

// Owned by one index buffer. All object strips start at index zero.
// A shorter prefix and a larger vertex range are safe to reuse.
struct CheckedStrip {
    uint64_t revision{};
    unsigned count{}, vertices{};

    bool valid(std::span<const uint16_t> strip, unsigned limit, uint64_t version)
    {
        if (optimizeObjects && version && version == revision && strip.size() <= count && limit >= vertices)
            return true;
        for (auto index : strip)
            if (index >= limit)
                return false;
        if (optimizeObjects)
            *this = {version, unsigned(strip.size()), limit};
        return true;
    }
};
}
