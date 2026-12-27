#pragma once
#ifdef IPAD_DISCARD_COMPARE
namespace render::mobile::discard_probe {
inline bool enabled{};
struct Counts {
    unsigned draws{}, tested{}, skipped{}, errors{};
};
inline Counts counts{};
}
#endif
