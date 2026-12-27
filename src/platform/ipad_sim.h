#pragma once

namespace ipad_sim {
#ifdef IPAD_SIM_COMPARE
inline bool enabled{};
#else
inline constexpr bool enabled = true;
#endif
}
