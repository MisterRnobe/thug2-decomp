#pragma once

#include <SDL3/SDL_timer.h>

namespace render {

// Each loading overlay owns one repeating timer. A cancelled tick may already be waiting for the screen lock.
template <void (*Draw)(SDL_TimerID)>
SDL_TimerID start_loading_timer(Uint32 period)
{
    return SDL_AddTimer(period, [](void*, SDL_TimerID id, Uint32 interval) {
        Draw(id);
        return interval;
    }, nullptr);
}

} // namespace render
