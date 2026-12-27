#pragma once
#include <cstdint>

namespace render {
struct GpuTexture;
namespace gles {
// Screen-space XYZRHW, packed BGRA, UV. The caller supplies the triangle
// order because glyphs and sprites number their four corners differently.
bool draw_hud(GpuTexture* texture, const void* vertices, unsigned count, const uint16_t* indices, bool text);

inline constexpr char hudVertex[] = R"(
    attribute vec4 position, colour;
    attribute vec2 uv;
    uniform vec4 viewport;
    uniform bool offscreen;
    varying lowp vec4 diffuse;
    varying mediump vec2 coord;
    void main() {
        vec2 xy = (position.xy - viewport.xy + 0.5) / viewport.zw;
        float y = 1.0 - 2.0 * xy.y;
        gl_Position = vec4(2.0 * xy.x - 1.0, offscreen ? -y : y, 2.0 * position.z - 1.0, 1.0);
        diffuse = colour.bgra;
        coord = uv;
    })";
inline constexpr char hudFragment[] = R"(
    precision mediump float;
    varying lowp vec4 diffuse;
    varying mediump vec2 coord;
    uniform sampler2D image;
    uniform bool textured;
    uniform float cutoff;
    void main() {
        vec4 c = 2.0 * diffuse;
        if (textured) c *= texture2D(image, coord);
        if (c.a < cutoff) discard;
        gl_FragColor = c;
    })";
// Full colour and alpha use the same factor as hudFragment. The game
// supplies straight colour, while the control atlas is premultiplied.
inline constexpr char hudTextureFragment[] = R"(
    precision mediump float;
    varying lowp vec4 diffuse;
    varying mediump vec2 coord;
    uniform sampler2D image;
    void main() { gl_FragColor = (2.0 * diffuse) * texture2D(image, coord); }
)";
inline constexpr char hudMaskFragment[] = R"(
    precision mediump float;
    varying lowp vec4 diffuse;
    varying mediump vec2 coord;
    uniform sampler2D image;
    uniform float cutoff;
    void main() {
        vec4 c = (2.0 * diffuse) * texture2D(image, coord);
        gl_FragColor = c * step(cutoff, c.a);
    }
)";
inline constexpr char hudSolidFragment[] = R"(
    precision mediump float;
    varying lowp vec4 diffuse;
    void main() { gl_FragColor = 2.0 * diffuse; }
)";
inline constexpr char controlsVertex[] = R"(
    attribute vec2 position, uv;
    attribute float colour;
    uniform vec4 viewport;
    varying lowp float opacity;
    varying mediump vec2 coord;
    void main() {
        vec2 xy = position / viewport.zw;
        gl_Position = vec4(2.0 * xy.x - 1.0, 1.0 - 2.0 * xy.y, 0.0, 1.0);
        coord = uv;
        opacity = colour;
    }
)";
inline constexpr char controlsFragment[] = R"(
    precision mediump float;
    uniform sampler2D image;
    varying mediump vec2 coord;
    varying lowp float opacity;
    void main() { gl_FragColor = texture2D(image, coord) * opacity; }
)";

#ifdef IPAD_HUD_COMPARE
namespace hud_probe {
inline bool enabled{};
struct Counts {
    unsigned generic{}, textured{}, masked{}, solid{}, controls{}, fastControls{};
};
inline Counts counts{};
}
#endif
} // namespace gles
} // namespace render
