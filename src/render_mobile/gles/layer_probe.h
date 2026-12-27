#pragma once
#ifdef IPAD_LAYER_COMPARE
namespace render::mobile::layer_probe {
inline bool enabled{}, measuring{};
struct Counts {
    unsigned frames{}, draws{}, continued{}, programs{}, textures{}, units{}, attributes{}, pointers{}, errors{};
};
inline Counts counts{};
struct Scope {
    bool previous = measuring;
    Scope() { measuring = true; }
    ~Scope() { measuring = previous; }
};
}
#define IPAD_LAYER_CALL(counter) do { if (::render::mobile::layer_probe::measuring) ++::render::mobile::layer_probe::counts.counter; } while (false)
#else
#define IPAD_LAYER_CALL(counter) ((void)0)
#endif
