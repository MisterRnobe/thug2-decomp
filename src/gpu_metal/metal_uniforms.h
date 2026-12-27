// Shared verbatim with the Metal shading-language compiler.
#ifdef __METAL_VERSION__
#include <metal_stdlib>
using namespace metal;
using Vec4 = float4;
using Mat4 = float4x4;
using UVec4 = uint4;
#else
#pragma once
#include <simd/simd.h>
namespace render::metal {
using Vec4 = simd_float4;
using Mat4 = simd_float4x4;
using UVec4 = simd_uint4;
#endif

struct VertexUniforms {
    Mat4 world_view, projection, normal_matrix, tex_transform[4];
    Vec4 viewport;
    UVec4 layout; // stride, normal offset, diffuse offset, pretransformed
    UVec4 uv_offsets, uv_sizes, texture_indices, transform_flags;
    UVec4 lighting;         // enabled, light mask, diffuse source, ambient source
    UVec4 material_sources; // specular and emissive sources, specular offset, enabled
    UVec4 options;          // normalize normals, local viewer, range fog, linear lights
    Vec4 material_diffuse, material_ambient, material_emissive, material_specular, ambient;
    Vec4 point;       // size, min, max, material specular power
    Vec4 point_scale; // scale coefficients and enabled flag
    Vec4 light_direction[8], light_diffuse[8], light_ambient[8], light_specular[8];
    Vec4 fog; // vertex fog: start, end, density, mode
};
struct FragmentUniforms {
    UVec4 program; // pixel program, number of passes, alpha bits, unlit
    UVec4 modes, stage_result;
    UVec4 rgb[4], alpha[4]; // op, arg1, arg2, arg0
    Vec4 constants[8], texture_factor, stage_constants[4], fog_colour;
    Vec4 table_fog;
    UVec4 test; // alpha function, reference, texture mask, fog enabled
};
#ifndef __METAL_VERSION__
static_assert(sizeof(VertexUniforms) < 4096 && sizeof(FragmentUniforms) < 4096);
}
#endif
