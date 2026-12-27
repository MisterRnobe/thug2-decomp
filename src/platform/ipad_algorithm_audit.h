#pragma once
#ifdef IPAD_ALGORITHM_AUDIT
#include <array>
#include <cstdint>
#include <pthread.h>

// One row per presentation, reset by the renderer. Simulation work may
// cover several ticks. The diagnostic only observes main-thread activity.
namespace ipad_audit {
enum Field {
    worldMeshes, treeCandidates, rescued, rescuedVisible, visible,
    strips, layered, sameTexture, sameMaterial, sameLayout, sameView,
    tickWalks, cleared, scanned, restarts, entities, modules, skipped,
    qbEntries, qbEarlyWait, qbStatements, rayQueries, withCache, withMovables,
    withCallback, rayHits, replayPasses, mismatch, scanNs, bitNs, count
};
inline constexpr const char* names[] = {
    "worldMeshes", "treeCandidates", "rescued", "rescuedVisible", "visible",
    "strips", "layered", "sameTexture", "sameMaterial", "sameLayout", "sameView",
    "tickWalks", "cleared", "scanned", "restarts", "entities", "modules", "skipped",
    "qbEntries", "qbEarlyWait", "qbStatements", "rayQueries", "withCache", "withMovables",
    "withCallback", "rayHits", "replayPasses", "mismatch", "scanNs", "bitNs"
};
static_assert(sizeof(names) / sizeof(*names) == count);
using Counts = std::array<uint32_t, count>;
inline Counts current{};
inline void add(Field field, unsigned amount = 1)
{
    if (pthread_main_np()) current[field] += amount;
}
}
#endif
