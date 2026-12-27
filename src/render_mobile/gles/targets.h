#pragma once
namespace render::gles {
#ifdef IPAD_CITY_COMPARE
inline bool optimizeSubmission = true;
#else
inline constexpr bool optimizeSubmission = false;
#endif
#ifdef IPAD_SCENE_EIGHTHS
inline unsigned sceneScale = IPAD_SCENE_EIGHTHS;
#else
inline unsigned sceneScale = 5;
#endif
constexpr unsigned scaled(unsigned value, unsigned scale) { return (value * scale + 4) / 8; }
void finish_target();
void use_target();
void restore_drawable_depth();
}
