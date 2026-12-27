#pragma once
#ifdef IPAD_PARTICLE_COMPARE
namespace render::gles::particle_probe {
inline bool enabled{};
struct Counts {
    unsigned full{}, reduced{}, specialized{}, errors{};
};
inline Counts counts{};
}
#endif
