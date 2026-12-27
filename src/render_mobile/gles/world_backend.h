#pragma once
#include "render_mobile/geometry.h"
namespace render::mobile {
Backend& world_backend();
void shutdown_world();
#ifdef IPAD_GPU_SKIN
bool draw_skin(const MeshView&, const Material&, unsigned buffer, const float* rows, unsigned count);
#endif
void draw_strip(const MeshView& input, const Material& material);
bool current_view(View&);
} // namespace render::mobile
