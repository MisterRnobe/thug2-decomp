#pragma once
#include <array>
#include <cstdint>

namespace island::far {
struct Row {
    std::array<float,3> centre;
    float radius;
    uint32_t material,group;
#ifdef IPAD_BOXES
    uint32_t sector;
    std::array<float,3> lo,hi;
#endif
};
#ifdef IPAD_BOXES
static_assert(sizeof(Row)==52);
#else
static_assert(sizeof(Row)==24);
#endif
inline constexpr unsigned unknown=8, all=9, range=10;
inline constexpr unsigned buildings=5, office=11, last=15;
inline unsigned omit;
inline bool drop(unsigned group) {
    return group && (omit==all || omit==group || (omit==buildings && group>=office));
}
inline bool scan;

inline unsigned skipped;
inline unsigned generation;
}
