#pragma once
#include <cstdint>

namespace render::mobile {
#ifdef IPAD_LEVEL_COMPARE
inline bool fastLevel{}, verifyRange{};
inline unsigned rangeChecks{}, rangeErrors{};
#else
inline constexpr bool fastLevel = true;
#endif
}
