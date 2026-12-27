#pragma once
#include <array>
#include <cstdint>

// The iPad renderer has one context. This cache mirrors the last commands
// actually sent, independently of the higher-level pass and material caches.
namespace render::glstate {
#ifdef IPAD_CACHE_COMPARE
inline bool enabled = false;
struct Counts {
    unsigned requests{}, saved{}, viewport{}, layers{}, frames{};
};
inline Counts counts{};
#elif defined(IPAD_NOOP_COMPARE)
inline constexpr bool enabled = false;
#else
inline constexpr bool enabled = true;
#endif

enum class Kind { state, viewport, layer };
template<class T>
struct Slot {
    T value{};
    bool known{};
    bool needs(T next, Kind kind = Kind::state)
    {
#ifdef IPAD_CACHE_COMPARE
        ++counts.requests;
#endif
        if (!enabled) { known = false; return true; }
        if (known && value == next) {
#ifdef IPAD_CACHE_COMPARE
            ++counts.saved;
            counts.viewport += kind == Kind::viewport;
            counts.layers += kind == Kind::layer;
#endif
            return false;
        }
        value = next;
        known = true;
        return true;
    }
};
struct Cache {
    Slot<std::array<int, 4>> viewport;
    Slot<unsigned> program, framebuffer, vertexBuffer, indexBuffer, unit;
// The iOS host also includes this type when only the GLES target runs raster probes.
#if defined(IPAD_RASTER_TEST) || defined(IPAD_WALK_GROUP)
    std::array<Slot<unsigned>, 8> textures;
#else
    std::array<Slot<unsigned>, 4> textures;
#endif
    std::array<Slot<bool>, 6> attribs;
    Slot<bool> blend, depth, cull, depthMask;
    Slot<unsigned> depthFunc, face, winding, equation;
    Slot<std::array<unsigned, 4>> factors;
};
inline Cache cache;
inline void reset() { cache = {}; }
} // namespace render::glstate
