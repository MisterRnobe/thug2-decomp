#pragma once
#include <array>

namespace render::mobile_range {
// Render-thread only. The simulation camera, visibility queries and
// animation timelines must not depend on the user's display setting.
inline unsigned metres = 60;
inline unsigned requested = metres;
inline unsigned rejected = 0;

inline bool outside(const std::array<float, 3>& camera, const std::array<float, 3>& centre, float radius)
{
    if (!metres || !(radius >= 0))
        return false;
    constexpr float inchesPerMetre = 100.0f / 2.54f;
    const float limit = metres * inchesPerMetre + radius;
    const float dx = centre[0] - camera[0];
    const float dy = centre[1] - camera[1];
    const float dz = centre[2] - camera[2];
    if (dx * dx + dy * dy + dz * dz > limit * limit) {
        ++rejected;
        return true;
    }
    return false;
}
} // namespace render::mobile_range
