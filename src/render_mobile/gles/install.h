#pragma once
struct SDL_Window;
namespace render::gles {
struct ControlOverlay;
struct DisplayHooks {
    void (*presented)(unsigned width, unsigned height);
    unsigned (*sceneEighths)();
    const ControlOverlay* (*controls)(){};
};
bool install(SDL_Window*, DisplayHooks);
} // namespace render::gles
