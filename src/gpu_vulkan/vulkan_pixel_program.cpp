#include "gpu_vulkan/vulkan_pixel_program.h"

namespace render::vulkan {
void apply_program(const ShaderProgram& program, FragmentKey* key)
{
    key->program = program.program;
    key->material_passes = program.material_passes;
    key->material_alpha_flags = program.material_alpha_flags;
    key->material_modes = program.material_modes;
    key->unlit = program.unlit ? 1 : 0;
}

} // namespace render::vulkan
