#pragma once
#include <cstdint>
namespace render::mobile::boston {
constexpr uint32_t magic=0x324f424d, side=2048;
struct Header { uint32_t tag,records,vertices,dimension; };
struct Record { uint64_t key; uint32_t first; uint16_t count,lod; };
static_assert(sizeof(Record)==16);
struct Counters { unsigned frames, meshes, triangles, layered, batches; };
inline Counters counts;
inline bool enabled=false, compareLod=false, reduced=false;
inline unsigned metres=15;
}
