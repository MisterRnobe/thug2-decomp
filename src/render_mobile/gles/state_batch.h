#pragma once
namespace render::state_batch {
#ifdef IPAD_STATE_BATCH_COMPARE
inline bool enabled = true;
inline struct Counts {
    unsigned units{}, textures{}, draws{}, bridges{}, gathered{};
} counts;
#else
inline constexpr bool enabled = true;
#endif
}
