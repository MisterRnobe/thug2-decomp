#pragma once
#include <cstdint>

namespace render::gles::trace {
// The game may run several simulation steps between two displayed frames.
inline unsigned tick{};
inline bool cancelled{};
inline float riderY{}, riderX{}, riderZ{};
inline unsigned cityEnd{};
#ifdef IPAD_GURNEY
inline bool presented{};
#endif
#ifdef IPAD_GPU_PROFILE
enum class Probe { normal, noBloom, smallScene, noParticles, serial, maskParticles };
inline Probe probe{};
void checkpoint(unsigned stage);
#endif
#ifdef IPAD_CITY_ROUTE
#ifdef IPAD_WAIT_COMPARE
inline bool sampleWaits{};
#endif
enum class Boundary { world, particles, afterParticles, post, hud, present, end };
void mark(Boundary boundary);
#endif
void request_capture();
void capture();
void frame(uint64_t beforeDraw, uint64_t draw, uint64_t swap, unsigned calls);
} // namespace render::gles::trace
