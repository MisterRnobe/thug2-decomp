#pragma once
#include "platform/material_probe.h"
namespace island::seven {
enum Mode { base,cpu,small,flat,one,empty,noWorld,skip };
inline Mode current=base;
inline unsigned scaledCalls{},vertices{};
inline bool requested{};
}
namespace island::arch {
enum Test { normal, flatAll, flatOpaque, merged, solidDecals, sortedOpaque, fragmentOnly, solidStatic, lateOnly };
inline bool armed, ready, running, decal;
inline Test test=normal;
inline void (*cleanup)();
inline unsigned blended, solidCalls, drawsFlat, pieces, tris, promoted, reordered, slot;
void run(void (*render)());
}
