#pragma once
#include "gles_state.h"

namespace render::gles::particles {
bool depth_supported();
bool attach_depth(Image&, unsigned width, unsigned height);
void finish();
void shutdown();
inline unsigned rendered{}, layers{}, calls{};
} // namespace render::gles::particles
