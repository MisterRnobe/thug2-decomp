#pragma once
struct SDL_Window;
namespace render::gles { struct ControlOverlay; }
const render::gles::ControlOverlay* control_overlay();
void install_touch(SDL_Window* window);
unsigned requested_scene_eighths();
void record_presented_frame(unsigned sceneWidth, unsigned sceneHeight);

#ifdef IPAD_DIAGNOSTIC_LEVEL
#ifdef IPAD_OVERLAY_COMPARE
void diagnostic_hide_overlay(bool hidden);
#endif
#ifdef IPAD_GURNEY
void diagnostic_gurney(unsigned scale, bool particles);
#endif
bool diagnostic_control();
void diagnostic_input(bool forward, bool jump);
#endif
