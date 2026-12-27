#pragma once
#ifdef IPAD_BATCH_COMPARE
namespace render::mobile::batch_probe {
inline bool enabled{};
#ifdef IPAD_RESIDENT_COMPARE
inline bool resident{};
inline unsigned uploaded{}, uploadErrors{};
#endif
#ifdef IPAD_STATIC_COMPARE
inline unsigned built{}, storage{};
#endif
struct Counts {
#ifdef IPAD_RESIDENT_COMPARE
    unsigned gpu{}, client{}, missed{};
#endif
    unsigned frames{}, strips{}, merged{}, layered{}, bytes{}, errors{};
};
inline Counts counts{};
}
#elif defined(THUG2_STATIC_STRIPS)
namespace render::mobile::batch_probe {
inline constexpr bool enabled = true, resident = true;
}
#endif
