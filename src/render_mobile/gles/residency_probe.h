#pragma once
#ifdef IPAD_RESIDENCY_AUDIT
#include <array>
namespace render::mobile::residency {
// Count submitted ranges, not inferred DRAM traffic. A resident draw can
// combine several source strips. Its vertex span can include unused vertices.
enum Kind { page, resident, solo, stale, unprepared, missed, direct, dynamicLayer, kinds };
struct Counts {
    unsigned draws{}, indices{}, vertexBytes{}, indexBytes{};
};
using Frame = std::array<Counts, kinds>;
inline Frame current{};
inline unsigned bridges{};
inline unsigned lookups{}, hits{};
inline bool active{};
inline void record(Kind kind, unsigned indices, unsigned clientVertices = 0, bool clientIndices = true)
{
    if (!active) return;
    auto& c = current[kind];
    ++c.draws;
    c.indices += indices;
    c.vertexBytes += clientVertices;
    if (clientIndices) c.indexBytes += indices * 2;
}
}
#endif
