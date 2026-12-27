#pragma once
struct SDL_Window;
namespace render {
class Gpu;
class GpuContext;
class UiBackend;
namespace metal {
Gpu& gpu();
GpuContext& context();
UiBackend& ui_backend();
bool attach_window(SDL_Window* window);
void detach_window();
} // namespace metal
} // namespace render
