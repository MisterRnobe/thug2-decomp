#pragma once
#include <array>

namespace render {
struct GpuTexture;
namespace gles {
// Latched at presentation alongside the scene scale. Blur still needs a texture.
inline bool directRequested{};
#ifdef IPAD_GURNEY
inline bool directApplied{};
#endif
// All passes use the game's pre-transformed quad in its original strip order.
enum class Effect : unsigned { Copy, Tint, Cutoff, Flat, Picture };
void discard_scene_depth(GpuTexture* scene);
bool draw_effect(Effect pass, GpuTexture* texture, const void* quad);

struct BlurKernel {
    std::array<float, 4> offsets, weights;
    bool horizontal;
};
bool draw_blur(GpuTexture* texture, const void* quad, const BlurKernel& kernel);

// The first tap replaces the target. Subsequent taps use SRC_ALPHA, ONE.
// Keep the original blend equation for coverage as well as RGB.
inline constexpr char blurFragment[] = R"(
    precision mediump float;
    varying mediump vec2 coord;
    uniform sampler2D image;
    uniform vec4 offsets, weights;
    uniform vec2 axis;
    void main() {
        vec4 a = texture2D(image, coord + offsets.x * axis);
        vec4 b = texture2D(image, coord + offsets.y * axis);
        vec4 c = texture2D(image, coord + offsets.z * axis);
        vec4 d = texture2D(image, coord + offsets.w * axis);
        gl_FragColor = vec4(a.rgb * weights.x + b.rgb * weights.y * b.a +
                            c.rgb * weights.z * c.a + d.rgb * weights.w * d.a,
                            a.a + b.a*b.a + c.a*c.a + d.a*d.a);
    })";

inline constexpr char effectFragment[] = R"(
    precision mediump float;
    varying lowp vec4 diffuse;
    varying mediump vec2 coord;
    uniform sampler2D image;
    uniform int program;
    uniform vec4 factor;
    void main() {
        if (program == 3) {
            gl_FragColor = diffuse;
            return;
        }
        vec4 t = texture2D(image, coord);
        if (program == 4) gl_FragColor = t;
        else if (program == 0) gl_FragColor = vec4(t.rgb, diffuse.a);
        else if (program == 1) gl_FragColor = vec4(2.0 * t.rgb * diffuse.rgb, t.a);
        else gl_FragColor = dot(t.rgb - factor.rgb, vec3(1.0)) + factor.a > 0.5 ? t : vec4(0.0);
    })";
} // namespace gles
} // namespace render
