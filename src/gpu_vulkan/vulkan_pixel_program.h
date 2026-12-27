#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "gpu_vulkan/ff_key.h"

// NOT ORIGINAL - which of the game's ps.1.1 pixel shaders a shader's text is (Gpu::create_pixel_shader is given the
// text the PC layer assembles: render_pc/pixel_shaders.cpp), as the fragment key's program (ff_key.h's PixelProgram):
// one of the six fixed shaders, or a material's generated shader with its passes, their blend modes and their alpha
// flags read back from the lines the generator writes - or the unlit twin of one of those (the level editor's Unlit
// view mode: render_pc/view_mode.cpp unlit_shader_source). Text the classifier doesn't know is the texture stages
// (kStages), and says so.
namespace render::vulkan {

using ::render::ShaderProgram;
using ::render::classify_pixel_shader;

// The program's part of a fragment key.
void apply_program(const ShaderProgram& program, FragmentKey* key);

} // namespace render::vulkan
