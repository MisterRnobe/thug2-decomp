#pragma once
#include "base/maths/mat4.h"
#include "engine/gfx/render_camera.h"
#include <cstdint>

namespace render::water_snapshot {
inline uint32_t label{}, texture{};
inline bool ribbon{};
bool replaying();
void begin();
void camera(const maths::Mat4*& orientation, const maths::Vec4*& position, CameraLens& lens, bool sky);
bool select(const uint8_t*& data, unsigned& count);
void frame(uint64_t ns, uint64_t swap);
}
