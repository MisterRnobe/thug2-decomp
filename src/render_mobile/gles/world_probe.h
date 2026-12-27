#pragma once
#ifdef IPAD_ISOLATE
#include "platform/isolate.h"
#endif
#ifdef IPAD_WORLD_PROFILE
#include <mach/mach_time.h>
#include <array>
#include <cstdint>

namespace render::world_probe {
enum Stage { other, pass, visibility, geometry, object, material, skin, state, layers,
             image, upload, drawStatic, drawDirect, drawLayer, fallback, tree, order, count };
inline constexpr const char* names[] = {"other","pass","visibility","geometry","object","material","skin",
    "state","layers","image","upload","drawStatic","drawDirect","drawLayer","fallback","tree","order"};
static_assert(sizeof(names)/sizeof(*names) == count);
struct Frame {
    uint64_t ticks[count]{};
    unsigned calls[count]{};
};
inline Frame current;
inline bool active{};
inline Stage stage{};
inline uint64_t previous{};

// Render thread only. Charge each interval to the innermost scope.
inline void enter(Stage next)
{
    const auto now = mach_absolute_time();
    current.ticks[stage] += now - previous;
    previous = now;
    stage = next;
}
struct Scope {
    Stage parent = stage;
    explicit Scope(Stage s) {
        if (active) {
            enter(s);
            ++current.calls[s];
        }
    }
    ~Scope() { if (active) enter(parent); }
};
inline void start()
{
    static unsigned sequence{};
    current = {};
    active = (++sequence % 4 == 0);
#ifdef IPAD_ISOLATE
    if (island::burst) active=false;
#endif
    stage = other;
    if (active) {
        current.calls[other] = 1;
        previous = mach_absolute_time();
    }
}
inline void stop()
{
    if (active) enter(other);
    active = false;
}
}
#define WORLD_SCOPE(name) ::render::world_probe::Scope profile_##name(::render::world_probe::name)
#else
#define WORLD_SCOPE(name) ((void)0)
#endif
#ifdef IPAD_WORLD_LIGHT
#define WORLD_DETAIL(name) ((void)0)
#else
#define WORLD_DETAIL(name) WORLD_SCOPE(name)
#endif
