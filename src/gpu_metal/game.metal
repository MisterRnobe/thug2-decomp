struct Raster {
    float4 position [[position]];
    float4 diffuse, specular;
    float3 uv0, uv1, uv2, uv3;
    float2 fog;
    float point_size [[point_size]];
};

float3 unit_vector(float3 v) { return dot(v, v) > 0 ? normalize(v) : float3(0); }

float4 material_source(uint source, float4 diffuse, float4 specular, float4 material)
{
    return source == 1 ? diffuse : source == 2 ? specular : material;
}

float fog_factor(float4 fog, float distance)
{
    if (fog.w == 1)
        return saturate(exp(-distance * fog.z));
    if (fog.w == 2)
        return exp(-distance * distance * fog.z * fog.z);
    if (fog.w == 3 && fog.y != fog.x)
        return saturate((fog.y - distance) / (fog.y - fog.x));
    return 1;
}

vertex Raster game_vertex(uint index [[vertex_id]], device const uchar* vertices [[buffer(0)]],
                          constant VertexUniforms& u [[buffer(1)]])
{
    Raster out;
    device const uchar* v = vertices + index * u.layout.x;
    float4 p = float4(float3(*reinterpret_cast<device const packed_float3*>(v)), 1.0);
    float4 eye = u.world_view * p;
    float3 normal = float3(0);
    if (u.layout.y != 0xffffffffu && !u.layout.w) {
        float3 object_normal = float3(*reinterpret_cast<device const packed_float3*>(v + u.layout.y));
        normal = (u.normal_matrix * float4(object_normal, 0)).xyz;
        if (u.options.x)
            normal = unit_vector(normal);
    }
    if (u.layout.w) {
        float rhw = *reinterpret_cast<device const float*>(v + 12);
        float w = rhw == 0 ? 1 : 1 / rhw;
        eye = float4(0, 0, w, 1);
        out.position = float4(((p.xy - u.viewport.xy + 0.5) / u.viewport.zw * 2 - 1) * float2(1, -1), p.z, 1) * w;
    } else {
        out.position = u.projection * eye;
        out.position.xy += out.position.w * float2(1, -1) / u.viewport.zw;
    }
    out.diffuse = u.layout.z == 0xffffffffu
                      ? float4(1)
                      : float4((*reinterpret_cast<device const uchar4*>(v + u.layout.z)).bgra) / 255.0;
    float4 specular = u.material_sources.z == 0xffffffffu
                          ? float4(0)
                          : float4((*reinterpret_cast<device const uchar4*>(v + u.material_sources.z)).bgra) / 255.0;
    out.specular = specular;
    if (u.lighting.x && !u.layout.w) {
        float3 ambient = 0, light = 0, highlights = 0;
        float3 to_eye = u.options.y ? -unit_vector(eye.xyz) : float3(0, 0, -1);
        for (uint i = 0; i < 8; ++i) {
            if (!(u.lighting.y & (1u << i)))
                continue;
            float3 direction = -unit_vector(u.light_direction[i].xyz);
            float brightness = max(dot(normal, direction), 0.0f);
            ambient += u.light_ambient[i].rgb;
            light += u.light_diffuse[i].rgb * brightness;
            if (u.material_sources.w && brightness > 0) {
                float h = max(dot(normal, unit_vector(direction + to_eye)), 0.0f);
                highlights += u.light_specular[i].rgb * (u.point.w > 0 ? pow(h, u.point.w) : 1);
            }
        }
        float4 cd = material_source(u.lighting.z, out.diffuse, specular, u.material_diffuse);
        float4 ca = material_source(u.lighting.w, out.diffuse, specular, u.material_ambient);
        float4 ce = material_source(u.material_sources.y, out.diffuse, specular, u.material_emissive);
        float4 cs = material_source(u.material_sources.x, out.diffuse, specular, u.material_specular);
        out.diffuse = saturate(float4(ce.rgb + (u.ambient.rgb + ambient) * ca.rgb + light * cd.rgb, cd.a));
        if (u.options.w) {
            float3 linear_light =
                pow(max(ce.rgb, float3(0)), float3(2.2)) + pow(max(cd.rgb, float3(0)), float3(2.2)) * (ambient + light);
            out.diffuse.rgb = pow(max(linear_light, float3(0)), float3(1.0 / 2.2));
        }
        out.specular = u.material_sources.w ? saturate(float4(cs.rgb * highlights, cs.a)) : float4(0);
    }
    float3 uv[4];
    for (uint i = 0; i < 4; i++) {
        const uint source = u.texture_indices[i] >> 16;
        float4 tc = float4(0, 0, 1, 0);
        uint dimensions = 3;
        if (source == 1)
            tc = float4(normal, 1);
        else if (source == 2)
            tc = float4(eye.xyz, 1);
        else if (source == 3)
            tc = float4(reflect(u.options.y ? unit_vector(eye.xyz) : float3(0, 0, 1), unit_vector(normal)), 1);
        else if (u.uv_offsets[i] != 0xffffffffu) {
            dimensions = u.uv_sizes[i];
            tc = float4(0);
            device const float* coords = reinterpret_cast<device const float*>(v + u.uv_offsets[i]);
            for (uint c = 0; c < dimensions; c++)
                tc[c] = coords[c];
            if (dimensions < 4)
                tc[dimensions] = 1;
        }
        const uint count = u.transform_flags[i] & 0xff;
        if (count) {
            tc = u.tex_transform[i] * tc;
            dimensions = min(count, 4u);
        }
        const float q = (u.transform_flags[i] & 256) ? tc[dimensions - 1] : 1;
        uv[i] = float3(tc.x, dimensions > 1 ? tc.y : 0, q);
    }
    out.uv0 = uv[0];
    out.uv1 = uv[1];
    out.uv2 = uv[2];
    out.uv3 = uv[3];
    out.fog =
        float2(u.layout.w && u.fog.w ? specular.a : fog_factor(u.fog, u.options.z ? length(eye.xyz) : eye.z), eye.z);
    float point = u.point.x;
    if (u.point_scale.w && !u.layout.w) {
        float d = length(eye.xyz);
        float atten = dot(u.point_scale.xyz, float3(1, d, d * d));
        if (atten > 0)
            point *= u.viewport.w * rsqrt(atten);
    }
    out.point_size = max(1.0f, clamp(point, u.point.y, max(u.point.y, u.point.z)));
    return out;
}

float4 argument(uint arg, float4 texel, float4 current, float4 diffuse, float4 factor, float4 stage_colour,
                float4 specular, float4 temp)
{
    float4 v;
    switch (arg & 15) {
    case 0:
        v = diffuse;
        break;
    case 2:
        v = texel;
        break;
    case 3:
        v = factor;
        break;
    case 4:
        v = specular;
        break;
    case 5:
        v = temp;
        break;
    case 6:
        v = stage_colour;
        break;
    default:
        v = current;
        break;
    }
    if (arg & 16)
        v = 1 - v;
    if (arg & 32)
        v = v.aaaa;
    return v;
}

float4 combine(uint4 state, float4 texel, float4 current, float4 diffuse, float4 factor, float4 stage_colour,
               float4 specular, float4 temp)
{
    float4 a = argument(state.y, texel, current, diffuse, factor, stage_colour, specular, temp);
    float4 b = argument(state.z, texel, current, diffuse, factor, stage_colour, specular, temp);
    float4 c = argument(state.w, texel, current, diffuse, factor, stage_colour, specular, temp);
    switch (state.x) {
    case 2:
        return a;
    case 3:
        return b;
    case 4:
        return a * b;
    case 5:
        return 2 * a * b;
    case 6:
        return 4 * a * b;
    case 7:
        return a + b;
    case 8:
        return a + b - 0.5;
    case 9:
        return 2 * (a + b - 0.5);
    case 10:
        return a - b;
    case 11:
        return a + b - a * b;
    case 12:
        return mix(b, a, diffuse.a);
    case 13:
        return mix(b, a, texel.a);
    case 14:
        return mix(b, a, factor.a);
    case 15:
        return a + b * (1 - texel.a);
    case 16:
        return mix(b, a, current.a);
    case 18:
        return a + b * a.a;
    case 19:
        return a * b + a.aaaa;
    case 20:
        return a + b * (1 - a.a);
    case 21:
        return (1 - a) * b + a.aaaa;
    case 24:
        return float4(dot(2 * a.rgb - 1, 2 * b.rgb - 1));
    case 25:
        return a * b + c;
    case 26:
        return mix(b, a, c);
    default:
        return current;
    }
}

fragment float4 game_fragment(Raster in [[stage_in]], constant FragmentUniforms& u [[buffer(0)]],
                              array<texture2d<float>, 4> textures [[texture(0)]],
                              array<sampler, 4> samplers [[sampler(0)]])
{
    const float3 uv[4] = {in.uv0, in.uv1, in.uv2, in.uv3};
    float4 t[4];
    for (uint i = 0; i < 4; ++i)
        t[i] = (u.test.z & (1u << i)) ? textures[i].sample(samplers[i], uv[i].xy / (uv[i].z == 0 ? 1 : uv[i].z))
                                      : float4(1);
    float4 v = u.program.w ? float4(0.5, 0.5, 0.5, in.diffuse.a) : in.diffuse;
    float4 c = u.constants[0], r = v, temp = 0;
    switch (u.program.x) {
    case 0:
        for (uint i = 0; i < 4 && u.rgb[i].x != 1; ++i) {
            float4 rgb = combine(u.rgb[i], t[i], r, v, u.texture_factor, u.stage_constants[i], in.specular, temp);
            float4 a = combine(u.alpha[i], t[i], r, v, u.texture_factor, u.stage_constants[i], in.specular, temp);
            float4 result = saturate(float4(rgb.rgb, u.rgb[i].x == 24 ? rgb.r : a.a));
            if (u.stage_result[i] == 5)
                temp = result;
            else
                r = result;
        }
        if (u.test.w & 2)
            r.rgb = saturate(r.rgb + in.specular.rgb);
        break;
    case 1:
        r = float4(4 * t[0].rgb * c.rgb * v.rgb, 2 * v.a * t[0].a);
        break;
    case 2:
        r = float4(2 * v.rgb * c.rgb, v.a);
        break;
    case 3:
        r = dot(t[0].rgb - c.rgb, float3(1)) + c.a > 0.5 ? t[0] : float4(0);
        break;
    case 4:
        r = float4(2 * v.a * t[0].a);
        break;
    case 5:
        r = float4(2 * u.constants[4].a * t[0].a);
        break;
    case 6:
        r = float4(4 * t[0].rgb * c.rgb * v.rgb, 2 * u.constants[4].a * t[0].a);
        break;
    case 7: {
        r = float4(2 * c.rgb * t[0].rgb, (u.program.z & 1) ? t[0].a : 2 * v.a * t[0].a);
        float previous_alpha = 0;
        for (uint i = 1; i < u.program.y && i < 4; i++) {
            float3 pass = 2 * u.constants[i].rgb * t[i].rgb;
            float fixed_alpha = u.constants[i].a;
            uint mode = u.modes[i];
            if (mode != 12 && mode != 13)
                previous_alpha = (u.program.z & (1u << i)) ? t[i].a : 2 * v.a * t[i].a;
            if (mode == 5)
                previous_alpha = saturate(previous_alpha);
            float a = previous_alpha;
            switch (mode) {
            case 1:
                r.rgb += pass * a;
                break;
            case 2:
                r.rgb += pass * fixed_alpha;
                break;
            case 3:
                r.rgb -= pass * a;
                break;
            case 4:
                r.rgb -= pass * fixed_alpha;
                break;
            case 5:
                r.rgb = mix(r.rgb, pass, saturate(a));
                break;
            case 6:
                r.rgb = mix(r.rgb, pass, fixed_alpha);
                break;
            case 7:
                r.rgb *= a;
                break;
            case 8:
                r.rgb *= fixed_alpha;
                break;
            case 9:
                r.rgb *= 1 + a;
                break;
            case 10:
                r.rgb *= 1 + fixed_alpha;
                break;
            case 12:
                r.rgb = mix(r.rgb, pass, i == 1 ? r.a : a);
                break;
            case 13:
                r.rgb = mix(pass, r.rgb, i == 1 ? r.a : a);
                break;
            }
        }
        r.rgb *= 2 * v.rgb;
        break;
    }
    }
    if (u.test.w & 1)
        r.rgb = mix(u.fog_colour.rgb, r.rgb, u.table_fog.w ? fog_factor(u.table_fog, in.fog.y) : in.fog.x);
    uint alpha = uint(round(saturate(r.a) * 255));
    bool ok = true;
    switch (u.test.x) {
    case 1:
        ok = false;
        break;
    case 2:
        ok = alpha < u.test.y;
        break;
    case 3:
        ok = alpha == u.test.y;
        break;
    case 4:
        ok = alpha <= u.test.y;
        break;
    case 5:
        ok = alpha > u.test.y;
        break;
    case 6:
        ok = alpha != u.test.y;
        break;
    case 7:
        ok = alpha >= u.test.y;
        break;
    }
    if (!ok)
        discard_fragment();
    return r;
}

struct CopyVertex {
    float4 position [[position]];
    float2 uv;
};
vertex CopyVertex copy_vertex(uint id [[vertex_id]], constant float4& region [[buffer(0)]])
{
    float2 uv = float2((id << 1) & 2, id & 2);
    return {float4(uv * float2(2, -2) + float2(-1, 1), 0, 1), region.xy + uv * region.zw};
}
fragment float4 copy_fragment(CopyVertex v [[stage_in]], texture2d<float> image [[texture(0)]],
                              texture2d<float, access::read> gamma [[texture(1)]], sampler s [[sampler(0)]],
                              constant uint2& options [[buffer(0)]])
{
    float4 c = image.sample(s, v.uv, level(float(options.x)));
    if (options.y) {
        uint3 lookup = uint3(round(saturate(c.rgb) * 255));
        c.rgb = float3(gamma.read(uint2(lookup.r, 0)).r, gamma.read(uint2(lookup.g, 0)).g,
                       gamma.read(uint2(lookup.b, 0)).b);
    }
    return c;
}

struct ClearVertex {
    float4 position [[position]];
};
vertex ClearVertex clear_vertex(uint id [[vertex_id]], constant float& z [[buffer(0)]])
{
    float2 uv = float2((id << 1) & 2, id & 2);
    return {float4(uv * float2(2, -2) + float2(-1, 1), z, 1)};
}
fragment float4 clear_fragment(constant float4& rgba [[buffer(0)]]) { return rgba; }
