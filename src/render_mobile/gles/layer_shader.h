#pragma once
#include "layers.h"
#include <string>
namespace render::mobile {
// Specialise at material creation. Constant sampler indices and straight-line
// expressions keep the ES 2 fragment shader within the SGX instruction limits.
struct LayerShader {
    std::string vertex, fragment;
};
// Only the first layer sets output alpha. Without textureAlpha, vertex
// colour can still lower alpha even if the image is completely opaque.
inline bool needs_cutoff(std::span<const Layer> layers, bool opaque)
{
    return !layers.empty() && layers.front().surface.alphaRef &&
           !(opaque && layers.front().surface.textureAlpha);
}
inline unsigned layer_key(std::span<const Layer> layers, bool opaque = false)
{
    unsigned key = layers.size();
    // Four 7-bit layer descriptions leave the top bit for alpha testing.
    if (needs_cutoff(layers, opaque))
        key |= 1u << 31;
    for (unsigned i = 0; i < layers.size(); ++i)
        key |= ((i ? layers[i].mode : 0u) | (layers[i].surface.textureAlpha ? 16u : 0u) |
                (layers[i].reflection ? 32u : 0u) |
                (layers[i].clampU || layers[i].clampV ? 64u : 0u)) << (3 + i * 7);
    return key;
}
inline LayerShader layer_shader(std::span<const Layer> layers, bool opaque = false, bool disableDiscard = false)
{
    LayerShader source;
    auto& vs = source.vertex;
    auto& fs = source.fragment;
    vs = R"(
attribute vec3 position;
attribute vec4 colour;
uniform mat4 clip,modelView;
uniform float flip;
varying lowp vec4 diffuse;
)";
    fs = R"(
precision mediump float;
uniform float cutoff;
varying lowp vec4 diffuse;
)";
    std::string coordinates, shade;
    for (unsigned i = 0; i < layers.size(); ++i) {
        auto n = std::to_string(i);
        auto uv = "uv" + n, tr = "warp" + n, st = "coord" + n;
        auto varying = "varying mediump vec2 " + st + ";\n";
        vs += varying + "uniform vec4 " + tr + ";\n";
        if (layers[i].reflection) {
            vs += "attribute vec3 " + uv + ";\n";
            coordinates += "{vec3 n=mat3(modelView)*" + uv + ";vec3 eye=(modelView*vec4(position,1.0)).xyz;"
                           "vec3 r=reflect(eye*inversesqrt(max(dot(eye,eye),1.e-12)),"
                           "n*inversesqrt(max(dot(n,n),1.e-12)));" + st + "=r.xy*" + tr + ".xy+" + tr + ".zw;}\n";
        } else {
            vs += "attribute vec2 " + uv + ";\n";
            coordinates += st + "=mat2(" + tr + ".xy,-" + tr + ".y," + tr + ".x)*" + uv + "+" + tr + ".zw;\n";
        }
        fs += varying + "uniform sampler2D image" + n + ";uniform vec4 tint" + n + ";\n";
        if (layers[i].clampU || layers[i].clampV) {
            const auto bounds = "bounds" + n;
            fs += "uniform vec4 " + bounds + ";\n";
            st = "clamp(" + st + "," + bounds + ".xy," + bounds + ".zw)";
        }
        auto mode = layers[i].mode;
        shade += "{vec4 t=texture2D(image" + n + "," + st + ");vec4 c=tint" + n + ";vec3 p=2.0*c.rgb*t.rgb;\n";
        if (!i || (mode != 12 && mode != 13))
            shade += layers[i].surface.textureAlpha ? "a=t.a;" : "a=2.0*t.a*diffuse.a;";
        if (!i)
            shade += "rgb=p;alpha=a;";
        else
            switch (mode) {
            case 1:
                shade += "rgb+=p*a;";
                break;
            case 2:
                shade += "rgb+=p*c.a;";
                break;
            case 3:
                shade += "rgb-=p*a;";
                break;
            case 4:
                shade += "rgb-=p*c.a;";
                break;
            case 5:
                shade += "a=clamp(a,0.0,1.0);rgb=mix(rgb,p,a);";
                break;
            case 6:
                shade += "rgb=mix(rgb,p,c.a);";
                break;
            case 7:
                shade += "rgb*=a;";
                break;
            case 8:
                shade += "rgb*=c.a;";
                break;
            case 9:
                shade += "rgb*=1.0+a;";
                break;
            case 10:
                shade += "rgb*=1.0+c.a;";
                break;
            case 12:
                shade += "rgb=mix(rgb,p,a);";
                break;
            case 13:
                shade += "rgb=mix(p,rgb,a);";
                break;
            }
        shade += "}\n";
    }
    vs += "void main(){vec4 "
          "p=clip*vec4(position,1.0);p.y*=flip;p.z=2.0*p.z-p.w;gl_Position=p;diffuse=colour.bgra;" +
          coordinates + "}\n";
    fs += "void main(){vec3 rgb;float alpha;float a;" + shade;
    if (!disableDiscard && needs_cutoff(layers, opaque))
        fs += "if(alpha<cutoff)discard;";
    fs += "gl_FragColor=vec4(2.0*rgb*diffuse.rgb,alpha);}\n";
    return source;
}
} // namespace render::mobile
