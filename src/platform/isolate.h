#pragma once
#include "platform/arch.h"
#include <cstdint>

// Shared only by the five iPad benchmark targets. A burst never crosses
// a simulation tick, scene unload or resource reset.
namespace island {
inline char mode;
inline bool manualView, berlinView;
inline unsigned viewCapture;
namespace drive {
inline bool on;
inline unsigned epoch;
struct Counters {
    unsigned passes{}, switched{}, overflow{}, uploads{}, bytes{}, errors{};
    unsigned levels[3]{};
};
inline Counters counts;
}
inline constexpr unsigned warm=60, length=300;
inline unsigned tick, leg, phase;
inline const char* name;
inline bool route, simulation, burst, retained, noSwap;
inline unsigned hits, misses, layers, skins, draws, swaps, errors;
inline bool graphics() { return mode=='B' || mode=='C' || mode=='D' || mode=='F' || mode=='G' || mode=='H' || mode=='I'; }
void measure(void (*render)());
void beforeSwap(unsigned drawable);
void tickDone(uint64_t start, uint64_t end, bool drawn);
}
