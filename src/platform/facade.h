#pragma once
#include <cstdint>
namespace island::facade {
struct Header { uint32_t magic,side,count; };
constexpr uint32_t magic=0x31434642;
struct Tile { uint16_t x,y,w,h; };
struct Sector { uint32_t id; float lo[3],hi[3]; Tile face[6]; };
static_assert(sizeof(Sector)==76);
constexpr unsigned axes[3][3]={{0,1,2},{0,2,1},{2,1,0}};
}
