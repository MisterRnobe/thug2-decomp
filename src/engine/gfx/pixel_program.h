#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace render {
// The six retail PS 1.1 shaders and the generated multi-pass material shader.
enum class PixelProgram : uint8_t {
    kStages = 0,                    // the fixed-function texture stages
    kTextureVertexX4 = 1,           // texture x pass colour x vertex colour x4, vertex alpha x texture alpha x2
    kVertexFactor = 2,              // vertex colour x pass colour x2, vertex alpha
    kBloomCutoff = 3,               // the bloom's cut-off: the texel where it is brighter than c0, else black
    kVertexAlphaTextureAlpha = 4,   // vertex alpha x texture alpha x2, in all four channels
    kConstantAlphaTextureAlpha = 5, // c4's alpha x texture alpha x2, in all four channels
    kTextureConstantAlpha = 6,      // texture x pass colour x vertex colour x4, c4's alpha x texture alpha x2
    kMaterial = 7,                  // a material's generated shader: FragmentKey's material_* fields
};

struct ShaderProgram {
    bool known = false; // the text was recognised
    PixelProgram program = PixelProgram::kStages;
    uint8_t material_passes = 0;
    uint8_t material_alpha_flags = 0;
    std::array<uint8_t, 4> material_modes{};
    bool unlit = false; // the program's unlit twin: the vertex colour read as 0.5 grey
};

[[nodiscard]] ShaderProgram classify_pixel_shader(std::string_view source);
} // namespace render
