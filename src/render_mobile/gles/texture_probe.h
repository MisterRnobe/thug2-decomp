#pragma once
#ifdef IPAD_TEXTURE_TRACE
#include "jump_trace.h"
#include <SDL3/SDL.h>
#include <vector>

namespace render::gles::texture_probe {
struct Event {
    unsigned tick, format, width, height;
    bool accelerated, preload;
    Uint64 decodeNs, opacityNs, uploadNs;
};
inline std::vector<Event> events;
inline bool preloading{}, done{};
inline void report()
{
    done = true;
    for (const auto& e : events)
        SDL_Log("texdecode %u %u %u %u %d %d %.5f %.5f %.5f", e.tick, e.format, e.width, e.height,
                int(e.accelerated), int(e.preload), e.decodeNs*1e-6, e.opacityNs*1e-6, e.uploadNs*1e-6);
}
}
#endif
