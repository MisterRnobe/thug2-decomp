#pragma once
namespace render::gles {
inline constexpr char trailVertex[] = R"(
    attribute vec3 position;
    attribute vec4 colour;
    attribute vec2 uv;
    uniform mat4 world, view, projection;
    uniform bool offscreen;
    varying lowp vec4 diffuse;
    varying mediump vec2 coord;
    void main() {
        vec4 p = projection * view * world * vec4(position, 1.0);
        if (offscreen) p.y = -p.y;
        p.z = 2.0 * p.z - p.w;
        gl_Position = p;
        diffuse = colour.bgra;
        coord = uv;
    })";
inline constexpr char trailFragment[] = R"(
    precision mediump float;
    varying lowp vec4 diffuse;
    varying mediump vec2 coord;
    uniform sampler2D image;
    uniform vec4 factor;
    uniform float cutoff, fixedAlpha;
    uniform bool textured, unlit, textureAlpha;
    uniform int program;
    void main() {
        vec3 rgb = unlit ? vec3(0.5) : diffuse.rgb;
        vec4 c = vec4(2.0 * rgb * factor.rgb, diffuse.a);
        if (textured) {
            vec4 t = texture2D(image, coord);
            float a = 2.0 * t.a * ((program == 5 || program == 6) ? fixedAlpha : diffuse.a);
            c = (program == 4 || program == 5) ? vec4(a) :
                vec4(4.0 * rgb * factor.rgb * t.rgb, textureAlpha ? t.a : a);
        }
        if (c.a < cutoff) discard;
        gl_FragColor = c;
    })";
} // namespace render::gles
