#pragma once
#include <SDL3/SDL.h>

namespace render::gles::noop {
inline bool active{};
inline unsigned draws{}, swaps{}, cold{};
#ifdef IPAD_GL_STAGES
enum class Mode { warm, baseline, nodraw, tiny, finish, offscreen, noop };
inline constexpr const char* names[] = {"warm", "baseline", "nodraw", "tiny", "finish", "offscreen", "noop"};
inline constexpr unsigned modes = 6;
inline Mode mode = Mode::warm;
inline unsigned frames{}, viewports{}, fences{}, errors{};
inline Uint64 fenceNs{};
inline Mode select(unsigned index, unsigned sections)
{
    // Each location gets all six modes, spread across different laps.
    return Mode(1 + (index % sections + index / sections) % modes);
}
inline void change(Mode next)
{
    if (mode == next) return;
    if (mode != Mode::warm)
        SDL_Log("glprobe %s frames=%u draws=%u tiny=%u fences=%u waited_ms=%.3f swaps=%u cold=%u errors=%u",
                names[unsigned(mode)], frames, draws, viewports, fences, double(fenceNs)*1e-6, swaps, cold, errors);
    frames = draws = viewports = fences = swaps = cold = errors = 0;
    fenceNs = 0;
    mode = next;
    active = next == Mode::noop;
}
#endif
inline void set(bool enabled)
{
#ifdef IPAD_GL_STAGES
    change(enabled ? Mode::noop : Mode::warm);
    return;
#endif
    if (active == enabled) return;
    if (active) SDL_Log("noop draws=%u swaps=%u cold=%u", draws, swaps, cold);
    draws = swaps = cold = 0;
    active = enabled;
}
} // namespace render::gles::noop
