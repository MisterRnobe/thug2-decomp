#pragma once
#include <array>
#include <cstdint>

namespace island::relief {
constexpr uint32_t magic=0x31444c42; // BLD1
struct Header { uint32_t tag, side, count, vertices; };
struct Range { uint32_t first, count; };
struct Mesh { uint32_t id; Range levels[3]; };
struct Corner { std::array<float,3> xyz; std::array<float,2> uv; };
static_assert(sizeof(Mesh)==28 && sizeof(Corner)==20);
}
