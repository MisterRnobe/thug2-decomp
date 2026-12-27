#include "gpu_metal/gpu_metal.h"
#include "gpu_metal/metal_gpu.h"
#include "gpu_metal/metal_state.h"
#include "gpu_metal/metal_uniforms.h"
#include "engine/gfx/rt_vertex_attributes.h"
#include "platform/run_log.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace render::metal {
using namespace gpu_value;
namespace {
using R = GpuRenderState;
using T = GpuStageState;
using S = GpuSamplerState;

Vec4 colour(uint32_t argb)
{
    return Vec4{float(argb >> 16 & 255), float(argb >> 8 & 255), float(argb & 255), float(argb >> 24)} / 255.f;
}
Vec4 vector_of(const GpuColour& colour) { return {colour[0], colour[1], colour[2], colour[3]}; }
Mat4 matrix(const GpuMatrix& from)
{
    // D3D row vectors and row-major matrices map directly to Metal column vectors and column-major matrices.
    Mat4 out;
    std::memcpy(&out, from.data(), sizeof(out));
    return out;
}

void fill_uniforms(const GpuStateBlock& block, const GpuViewport& vp, uint32_t stride, VertexUniforms& v,
                   FragmentUniforms& f)
{
    const auto attr = rt::vertex_attributes(block.vertex_format);
    const auto rs = [&](R r) { return block.render_state(r); };
    const auto view = matrix(block.transforms[1]);
    v.world_view = simd_mul(view, matrix(block.transforms[0]));
    if (simd_determinant(v.world_view) != 0)
        v.normal_matrix = simd_transpose(simd_inverse(v.world_view));
    v.projection = matrix(block.transforms[2]);
    v.viewport = {float(vp.x), float(vp.y), float(vp.width), float(vp.height)};
    v.layout = {stride, attr.normal, attr.colour, (block.vertex_format & 0xe) == kFvfXyzRhw};
    v.lighting = {rs(R::kLighting), block.lights_enabled, rs(R::kColourVertex) ? rs(R::kDiffuseMaterialSource) : 0,
                  rs(R::kColourVertex) ? rs(R::kAmbientMaterialSource) : 0};
    v.material_diffuse = vector_of(block.material.diffuse);
    v.material_ambient = vector_of(block.material.ambient);
    v.material_emissive = vector_of(block.material.emissive);
    v.ambient = colour(rs(R::kAmbient));
    v.material_specular = vector_of(block.material.specular);
    const auto fvf = block.vertex_format;
    namespace bits = rt::vertex_format_bits;
    const auto vertex_base = rt::vertex_attributes(fvf & ~bits::kTexCountMask).bytes;
    v.material_sources = {rs(R::kColourVertex) ? rs(R::kSpecularMaterialSource) : 0,
                          rs(R::kColourVertex) ? rs(R::kEmissiveMaterialSource) : 0,
                          (fvf & kFvfSpecular) ? vertex_base - 4 : rt::kNoAttribute, rs(R::kSpecularEnable)};
    v.options = {rs(R::kNormalizeNormals), rs(R::kLocalViewer), rs(R::kRangeFogEnable), rs(R::kLinearLights)};
    const auto fp = [&](R r) { return std::bit_cast<float>(rs(r)); };
    v.point = {fp(R::kPointSize), fp(R::kPointSizeMin), fp(R::kPointSizeMax), block.material.power};
    v.point_scale = {fp(R::kPointScaleA), fp(R::kPointScaleB), fp(R::kPointScaleC), float(rs(R::kPointScaleEnable))};
    for (unsigned i = 0; i < 8; i++) {
        const auto& l = block.lights[i];
        v.light_direction[i] = simd_mul(view, Vec4{l.direction[0], l.direction[1], l.direction[2], 0});
        v.light_specular[i] = vector_of(l.specular);
        v.light_diffuse[i] = vector_of(l.diffuse);
        v.light_ambient[i] = vector_of(l.ambient);
        f.constants[i] = simd_clamp(vector_of(block.pixel_constants[i]), Vec4{-1, -1, -1, -1}, Vec4{1, 1, 1, 1});
    }
    const auto fog_mode = rs(R::kFogVertexMode);
    v.fog = {std::bit_cast<float>(rs(R::kFogStart)), std::bit_cast<float>(rs(R::kFogEnd)),
             std::bit_cast<float>(rs(R::kFogDensity)), float(fog_mode)};
    f.table_fog = v.fog;
    f.table_fog.w = float(rs(R::kFogTableMode));
    f.texture_factor = colour(rs(R::kTextureFactor));
    f.fog_colour = colour(rs(R::kFogColour));
    f.test = {rs(R::kAlphaTestEnable) ? rs(R::kAlphaFunc) : kCompareAlways, rs(R::kAlphaRef) & 255, 0,
              (rs(R::kFogEnable) ? 1u : 0u) | (rs(R::kSpecularEnable) ? 2u : 0u)};
    if (const auto* shader = state().bound.pixel) {
        const auto& p = shader->program;
        f.program = {static_cast<uint32_t>(p.program), p.material_passes, p.material_alpha_flags, p.unlit ? 1u : 0u};
        for (unsigned i = 0; i < 4; i++)
            f.modes[i] = p.material_modes[i];
    }
    for (unsigned i = 0; i < 4; i++) {
        const auto ts = [&](T t) { return block.stage_state(i, t); };
        v.texture_indices[i] = ts(T::kTexCoordIndex);
        const auto tex_set = v.texture_indices[i] & 65535;
        v.uv_offsets[i] = rt::kNoAttribute;
        if (tex_set < std::min(8u, (fvf & bits::kTexCountMask) >> bits::kTexCountShift)) {
            uint32_t offset = vertex_base;
            for (unsigned set = 0; set <= tex_set; ++set) {
                const auto code = (fvf >> (16 + 2 * set)) & 3u;
                const auto count = code == 3 ? 1u : code + 2u;
                v.uv_offsets[i] = offset;
                v.uv_sizes[i] = count;
                offset += count * sizeof(float);
            }
        }
        v.transform_flags[i] = ts(T::kTextureTransformFlags);
        v.tex_transform[i] = matrix(block.transforms[3 + i]);
        f.rgb[i] = {ts(T::kColourOp), ts(T::kColourArg1), ts(T::kColourArg2), ts(T::kColourArg0)};
        f.alpha[i] = {ts(T::kAlphaOp), ts(T::kAlphaArg1), ts(T::kAlphaArg2), ts(T::kAlphaArg0)};
        if (state().bound.textures[i])
            f.test.z |= 1u << i;
        f.stage_result[i] = ts(T::kResultArg);
        f.stage_constants[i] = colour(ts(T::kConstant));
    }
}

MTLBlendFactor blend(uint32_t factor, bool alpha)
{
    switch (factor) {
    case 1:
        return MTLBlendFactorZero;
    case 2:
        return MTLBlendFactorOne;
    case 3:
        return alpha ? MTLBlendFactorSourceAlpha : MTLBlendFactorSourceColor;
    case 4:
        return alpha ? MTLBlendFactorOneMinusSourceAlpha : MTLBlendFactorOneMinusSourceColor;
    case 5:
        return MTLBlendFactorSourceAlpha;
    case 6:
        return MTLBlendFactorOneMinusSourceAlpha;
    case 7:
        return MTLBlendFactorDestinationAlpha;
    case 8:
        return MTLBlendFactorOneMinusDestinationAlpha;
    case 9:
        return alpha ? MTLBlendFactorDestinationAlpha : MTLBlendFactorDestinationColor;
    case 10:
        return alpha ? MTLBlendFactorOneMinusDestinationAlpha : MTLBlendFactorOneMinusDestinationColor;
    case 11:
        return MTLBlendFactorSourceAlphaSaturated;
    case 14:
        return alpha ? MTLBlendFactorBlendAlpha : MTLBlendFactorBlendColor;
    case 15:
        return alpha ? MTLBlendFactorOneMinusBlendAlpha : MTLBlendFactorOneMinusBlendColor;
    default:
        return MTLBlendFactorOne;
    }
}
MTLBlendOperation operation(uint32_t value)
{
    switch (value) {
    case 2:
        return MTLBlendOperationSubtract;
    case 3:
        return MTLBlendOperationReverseSubtract;
    case 4:
        return MTLBlendOperationMin;
    case 5:
        return MTLBlendOperationMax;
    default:
        return MTLBlendOperationAdd;
    }
}

enum class PassKind : uint32_t { game, copy, clear };

id<MTLRenderPipelineState> pipeline(const GpuStateBlock& b, MTLPixelFormat format, MTLPixelFormat depth, PassKind kind,
                                    bool clear_colour = true)
{
    auto& s = state();
    const auto rs = [&](R r) { return b.render_state(r); };
    const bool game = kind == PassKind::game;
    const uint32_t write = game ? rs(R::kColourWriteEnable) : (clear_colour ? 15 : 0);
    const bool blends = game && rs(R::kAlphaBlendEnable);
    const std::array<uint32_t, 9> key{static_cast<uint32_t>(format),
                                      static_cast<uint32_t>(depth),
                                      write,
                                      blends,
                                      blends ? rs(R::kSrcBlend) : 0,
                                      blends ? rs(R::kDestBlend) : 0,
                                      blends ? rs(R::kBlendOp) : 0,
                                      static_cast<uint32_t>(kind),
                                      0};
    if (auto it = s.pipelines.find(key); it != s.pipelines.end())
        return it->second;
    auto d = [MTLRenderPipelineDescriptor new];
    d.vertexFunction = [s.library newFunctionWithName:game                     ? @"game_vertex"
                                                      : kind == PassKind::copy ? @"copy_vertex"
                                                                               : @"clear_vertex"];
    d.fragmentFunction = [s.library newFunctionWithName:game                     ? @"game_fragment"
                                                        : kind == PassKind::copy ? @"copy_fragment"
                                                                                 : @"clear_fragment"];
    auto c = d.colorAttachments[0];
    c.pixelFormat = format;
    c.writeMask = MTLColorWriteMask(((write & 1) << 3) | ((write & 2) << 1) | ((write & 4) >> 1) | ((write & 8) >> 3));
    c.blendingEnabled = blends;
    if (blends) {
        c.sourceRGBBlendFactor = blend(key[4], false);
        c.sourceAlphaBlendFactor = blend(key[4], true);
        c.destinationRGBBlendFactor = blend(key[5], false);
        c.destinationAlphaBlendFactor = blend(key[5], true);
        c.rgbBlendOperation = c.alphaBlendOperation = operation(key[6]);
    }
    d.depthAttachmentPixelFormat = depth;
    if (depth == MTLPixelFormatDepth32Float_Stencil8)
        d.stencilAttachmentPixelFormat = depth;
    NSError* error = nil;
    auto result = [s.device newRenderPipelineStateWithDescriptor:d error:&error];
    if (!result)
        get_log("Metal: render pipeline: %s", error.localizedDescription.UTF8String);
    s.pipelines.emplace(key, result);
    return result;
}

MTLSamplerAddressMode address(uint32_t mode)
{
    switch (mode) {
    case 1:
        return MTLSamplerAddressModeRepeat;
    case 2:
        return MTLSamplerAddressModeMirrorRepeat;
    case 4:
        return MTLSamplerAddressModeClampToBorderColor;
    case 5:
        return MTLSamplerAddressModeMirrorClampToEdge;
    default:
        return MTLSamplerAddressModeClampToEdge;
    }
}
id<MTLSamplerState> sampler(std::array<uint32_t, 6> key)
{
    auto& s = state();
    if (auto it = s.samplers.find(key); it != s.samplers.end())
        return it->second;
    auto d = [MTLSamplerDescriptor new];
    d.sAddressMode = address(key[0]);
    d.tAddressMode = address(key[1]);
    d.minFilter = key[2] >= kFilterLinear ? MTLSamplerMinMagFilterLinear : MTLSamplerMinMagFilterNearest;
    d.magFilter = key[3] >= kFilterLinear ? MTLSamplerMinMagFilterLinear : MTLSamplerMinMagFilterNearest;
    d.mipFilter = key[4] == 0 ? MTLSamplerMipFilterNotMipmapped
                              : (key[4] == 1 ? MTLSamplerMipFilterNearest : MTLSamplerMipFilterLinear);
    d.maxAnisotropy = std::clamp(key[5], 1u, 16u);
    auto result = [s.device newSamplerStateWithDescriptor:d];
    s.samplers.emplace(key, result);
    return result;
}
id<MTLDepthStencilState> depth_state(uint32_t cmp, bool write, bool replace_stencil = false)
{
    auto& s = state();
    cmp = std::clamp(cmp, 1u, 8u);
    const auto key = cmp | (write ? 16 : 0) | (replace_stencil ? 32 : 0);
    if (auto it = s.depths.find(key); it != s.depths.end())
        return it->second;
    auto d = [MTLDepthStencilDescriptor new];
    d.depthCompareFunction = static_cast<MTLCompareFunction>(cmp - 1);
    d.depthWriteEnabled = write;
    if (replace_stencil) {
        auto stencil = [MTLStencilDescriptor new];
        stencil.stencilCompareFunction = MTLCompareFunctionAlways;
        stencil.depthStencilPassOperation = MTLStencilOperationReplace;
        d.frontFaceStencil = stencil;
        d.backFaceStencil = stencil;
    }
    auto result = [s.device newDepthStencilStateWithDescriptor:d];
    s.depths.emplace(key, result);
    return result;
}

bool compatible_depth()
{
    auto& s = state();
    if (!s.depth || !s.target)
        return false;
    auto d = size_at(*s.depth->image, s.depth->level), c = size_at(*s.target->image, s.target->level);
    return d.width == c.width && d.height == c.height;
}
id<MTLRenderCommandEncoder> pass(uint32_t clear = 0, uint32_t argb = 0, float z = 1, uint32_t stencil = 0)
{
    auto& s = state();
    if (!s.target)
        return nil;
    if (clear)
        end_pass();
    if (s.encoder)
        return s.encoder;
    auto desc = [MTLRenderPassDescriptor renderPassDescriptor];
    auto c = desc.colorAttachments[0];
    s.target->image->levels[s.target->level].gpu_modified = true;
    c.texture = s.target->image->texture;
    c.level = s.target->level;
    c.loadAction = (clear & kClearTarget) ? MTLLoadActionClear : MTLLoadActionLoad;
    c.storeAction = MTLStoreActionStore;
    const auto rgb = colour(argb);
    c.clearColor = MTLClearColorMake(rgb.x, rgb.y, rgb.z, rgb.w);
    if (compatible_depth()) {
        auto d = desc.depthAttachment;
        d.texture = s.depth->image->texture;
        d.level = s.depth->level;
        d.clearDepth = z;
        d.loadAction = (clear & kClearDepth) ? MTLLoadActionClear : MTLLoadActionLoad;
        d.storeAction = MTLStoreActionStore;
        if (d.texture.pixelFormat == MTLPixelFormatDepth32Float_Stencil8) {
            desc.stencilAttachment.texture = d.texture;
            desc.stencilAttachment.level = d.level;
            desc.stencilAttachment.clearStencil = stencil;
            desc.stencilAttachment.loadAction = (clear & kClearStencil) ? MTLLoadActionClear : MTLLoadActionLoad;
            desc.stencilAttachment.storeAction = MTLStoreActionStore;
        }
    }
    desc.visibilityResultBuffer = s.visibility;
    s.encoder = [commands() renderCommandEncoderWithDescriptor:desc];
    if (s.visibility)
        [s.encoder setVisibilityResultMode:MTLVisibilityResultModeCounting offset:0];
    return s.encoder;
}

struct Primitive {
    MTLPrimitiveType type;
    size_t elements;
    bool fan;
};
Primitive primitive(GpuPrimitive type, uint32_t count)
{
    if (!count)
        return {};
    switch (type) {
    case GpuPrimitive::kPointList:
        return {MTLPrimitiveTypePoint, count, false};
    case GpuPrimitive::kLineList:
        return {MTLPrimitiveTypeLine, 2ull * count, false};
    case GpuPrimitive::kLineStrip:
        return {MTLPrimitiveTypeLineStrip, 1ull + count, false};
    case GpuPrimitive::kTriangleList:
        return {MTLPrimitiveTypeTriangle, 3ull * count, false};
    case GpuPrimitive::kTriangleStrip:
        return {MTLPrimitiveTypeTriangleStrip, 2ull + count, false};
    case GpuPrimitive::kTriangleFan:
        return {MTLPrimitiveTypeTriangle, 2ull + count, true};
    }
    return {};
}

bool configure_draw(const GpuStateBlock& b, const GpuViewport& vp, id<MTLBuffer> data, size_t offset, uint32_t stride)
{
    auto& s = state();
    auto enc = pass();
    if (!enc || !data || !vp.width || !vp.height)
        return false;
    const auto rs = [&](R r) { return b.render_state(r); };
    const bool depth = compatible_depth();
    auto p = pipeline(b, s.target->image->texture.pixelFormat,
                      depth ? s.depth->image->texture.pixelFormat : MTLPixelFormatInvalid, PassKind::game);
    if (!p)
        return false;
    [enc setRenderPipelineState:p];
    [enc setDepthStencilState:depth_state(depth && rs(R::kZEnable) ? rs(R::kZFunc) : kCompareAlways,
                                          depth && rs(R::kZEnable) && rs(R::kZWriteEnable))];
    [enc setCullMode:rs(R::kCullMode) == kCullClockwise
                         ? MTLCullModeFront
                         : (rs(R::kCullMode) == kCullCounterClockwise ? MTLCullModeBack : MTLCullModeNone)];
    [enc setFrontFacingWinding:MTLWindingClockwise];
    [enc setTriangleFillMode:rs(R::kFillMode) == kFillWireframe ? MTLTriangleFillModeLines : MTLTriangleFillModeFill];
    const auto factor = colour(rs(R::kBlendFactor));
    [enc setBlendColorRed:factor.x green:factor.y blue:factor.z alpha:factor.w];
    [enc setDepthBias:std::bit_cast<float>(rs(R::kDepthBias))
           slopeScale:std::bit_cast<float>(rs(R::kSlopeScaleDepthBias))
                clamp:0];
    [enc
        setViewport:(MTLViewport){double(vp.x), double(vp.y), double(vp.width), double(vp.height), vp.min_z, vp.max_z}];
    auto area = size_at(*s.target->image, s.target->level);
    [enc setScissorRect:(MTLScissorRect){0, 0, area.width, area.height}];
    VertexUniforms vu{};
    FragmentUniforms fu{};
    fill_uniforms(b, vp, stride, vu, fu);
    [enc setVertexBuffer:data offset:offset atIndex:0];
    [enc setVertexBytes:&vu length:sizeof(vu) atIndex:1];
    [enc setFragmentBytes:&fu length:sizeof(fu) atIndex:0];
    for (uint32_t i = 0; i < 4; i++) {
        auto* tex = s.bound.textures[i];
        // Binding an attachment for sampling in its own pass would be a feedback loop.
        if (tex && (tex->image == s.target->image || (depth && tex->image == s.depth->image)))
            tex = nullptr;
        auto get = [&](S st) { return b.sampler_state(i, st); };
        [enc setFragmentTexture:tex ? tex->image->texture : s.white atIndex:i];
        [enc setFragmentSamplerState:sampler({get(S::kAddressU), get(S::kAddressV), get(S::kMinFilter),
                                              get(S::kMagFilter), get(S::kMipFilter), get(S::kMaxAnisotropy)})
                             atIndex:i];
    }
    return true;
}

Upload upload(const void* data, size_t length)
{
    auto result = allocate_upload(length);
    if (result.buffer)
        std::memcpy(result.bytes(), data, length);
    return result;
}

long encode(Primitive prim, id<MTLBuffer> vertices, size_t offset, uint32_t stride, uint32_t first,
            id<MTLBuffer> indices, size_t index_offset, MTLIndexType index_type, int32_t base)
{
    if (!prim.elements)
        return kResultOk;
    if (!vertices || !stride || offset >= vertices.length)
        return kResultInvalidCall;
    const uint32_t size = index_type == MTLIndexTypeUInt32 ? 4 : 2;
    if (indices && (index_offset > indices.length || prim.elements > (indices.length - index_offset) / size))
        return kResultInvalidCall;
    if (!indices && (uint64_t(first) + prim.elements) > (vertices.length - offset) / stride)
        return kResultInvalidCall;
    const auto vertex_bytes = rt::vertex_attributes(gpu().state_block().vertex_format).bytes;
    if (!vertex_bytes || vertex_bytes > stride)
        return kResultInvalidCall;
    if (prim.fan) {
        const size_t count = (prim.elements - 2) * 3;
        auto converted = allocate_upload(count * sizeof(uint32_t));
        if (!converted.buffer)
            return kResultFail;
        auto* out = reinterpret_cast<uint32_t*>(converted.bytes());
        auto index = [&](size_t i) -> uint32_t {
            if (!indices)
                return first + static_cast<uint32_t>(i);
            auto* p = static_cast<const uint8_t*>(indices.contents) + index_offset + i * size;
            uint32_t value = 0;
            std::memcpy(&value, p, size);
            return value;
        };
        for (size_t i = 0; i < prim.elements - 2; ++i) {
            *out++ = index(0);
            *out++ = index(i + 1);
            *out++ = index(i + 2);
        }
        indices = converted.buffer;
        index_offset = converted.offset;
        index_type = MTLIndexTypeUInt32;
        prim.elements = count;
    } else if (indices && index_offset % 4) {
        auto aligned = upload(static_cast<const uint8_t*>(indices.contents) + index_offset, prim.elements * size);
        if (!aligned.buffer)
            return kResultFail;
        indices = aligned.buffer;
        index_offset = aligned.offset;
    }
    GpuViewport viewport;
    gpu().get_viewport(&viewport);
    if (!configure_draw(gpu().state_block(), viewport, vertices, offset, stride))
        return kResultFail;
    auto enc = state().encoder;
    if (indices)
        [enc drawIndexedPrimitives:prim.type
                        indexCount:prim.elements
                         indexType:index_type
                       indexBuffer:indices
                 indexBufferOffset:index_offset
                     instanceCount:1
                        baseVertex:base
                      baseInstance:0];
    else
        [enc drawPrimitives:prim.type vertexStart:first vertexCount:prim.elements];
    return kResultOk;
}
} // namespace

id<MTLRenderCommandEncoder> ui_encoder() { return pass(); }

long MetalGpu::draw(GpuPrimitive type, uint32_t first, uint32_t count)
{
    @autoreleasepool {
        std::lock_guard lock(state().mutex);
        auto& source = state().bound.sources[0];
        if (!source.buffer || source.buffer->locked)
            return kResultInvalidCall;
        source.buffer->used = true;
        return encode(primitive(type, count), source.buffer->data, source.offset, source.stride, first, nil, 0,
                      MTLIndexTypeUInt16, 0);
    }
}
long MetalGpu::draw_indexed(GpuPrimitive type, int32_t base, uint32_t min_index, uint32_t vertices, uint32_t first,
                            uint32_t count)
{
    @autoreleasepool {
        std::lock_guard lock(state().mutex);
        auto& src = state().bound.sources[0];
        auto* idx = state().bound.indices;
        if (!src.buffer || !idx || !src.stride || idx->locked || src.buffer->locked)
            return kResultInvalidCall;
        const int64_t start = int64_t(base) + min_index;
        if (start < 0 || (start + vertices) > (src.buffer->data.length - src.offset) / src.stride)
            return kResultInvalidCall;
        const bool wide = idx->format != kFormatIndex16;
        src.buffer->used = idx->used = true;
        return encode(primitive(type, count), src.buffer->data, src.offset, src.stride, 0, idx->data,
                      size_t(first) * (wide ? 4 : 2), wide ? MTLIndexTypeUInt32 : MTLIndexTypeUInt16, base);
    }
}
long MetalGpu::draw_from_memory(GpuPrimitive type, uint32_t count, const void* data, uint32_t stride)
{
    @autoreleasepool {
        std::lock_guard lock(state().mutex);
        const auto p = primitive(type, count);
        if (!p.elements)
            return kResultOk;
        if (!data || !stride || p.elements > state().device.maxBufferLength / stride)
            return kResultInvalidCall;
        auto v = upload(data, p.elements * stride);
        if (!v.buffer)
            return kResultFail;
        return encode(p, v.buffer, v.offset, stride, 0, nil, 0, MTLIndexTypeUInt16, 0);
    }
}
long MetalGpu::draw_indexed_from_memory(GpuPrimitive type, uint32_t min_index, uint32_t n, uint32_t count,
                                        const void* index_data, uint32_t fmt, const void* data, uint32_t stride)
{
    @autoreleasepool {
        std::lock_guard lock(state().mutex);
        const auto p = primitive(type, count);
        if (!p.elements)
            return kResultOk;
        const bool wide = fmt != kFormatIndex16;
        if ((wide && fmt != 102) || !index_data || !data || !stride || !n ||
            uint64_t(min_index) + n > state().device.maxBufferLength / stride ||
            p.elements > state().device.maxBufferLength / (wide ? 4 : 2))
            return kResultInvalidCall;
        auto v = upload(static_cast<const uint8_t*>(data) + size_t(min_index) * stride, size_t(n) * stride);
        auto i = upload(index_data, p.elements * (wide ? 4 : 2));
        if (!v.buffer || !i.buffer)
            return kResultFail;
        return encode(p, v.buffer, v.offset, stride, 0, i.buffer, i.offset,
                      wide ? MTLIndexTypeUInt32 : MTLIndexTypeUInt16, -int32_t(min_index));
    }
}

bool draw_copy(id<MTLTexture> src, uint32_t src_level, const GpuRect& r, id<MTLTexture> dst, uint32_t dst_level,
               const GpuRect& t, bool linear, bool display)
{
    end_pass();
    auto p = pipeline(gpu().state_block(), dst.pixelFormat, MTLPixelFormatInvalid, PassKind::copy);
    if (!p)
        return false;
    auto desc = [MTLRenderPassDescriptor renderPassDescriptor];
    auto colour = desc.colorAttachments[0];
    colour.texture = dst;
    colour.level = dst_level;
    colour.loadAction = display ? MTLLoadActionDontCare : MTLLoadActionLoad;
    colour.storeAction = MTLStoreActionStore;
    auto enc = [commands() renderCommandEncoderWithDescriptor:desc];
    if (!enc)
        return false;
    [enc setRenderPipelineState:p];
    [enc setViewport:(MTLViewport){double(t.left), double(t.top), double(t.right - t.left), double(t.bottom - t.top), 0,
                                   1}];
    const float w = std::max(NSUInteger(1), src.width >> src_level),
                h = std::max(NSUInteger(1), src.height >> src_level);
    Vec4 region{r.left / w, r.top / h, (r.right - r.left) / w, (r.bottom - r.top) / h};
    [enc setVertexBytes:&region length:sizeof(region) atIndex:0];
    [enc setFragmentTexture:src atIndex:0];
    const bool apply_gamma = display && !state().settings.windowed && state().gamma != nil;
    const uint32_t options[2] = {src_level, apply_gamma};
    [enc setFragmentTexture:apply_gamma ? state().gamma : state().white atIndex:1];
    [enc setFragmentBytes:options length:sizeof(options) atIndex:0];
    const uint32_t filter = linear ? kFilterLinear : kFilterPoint;
    [enc setFragmentSamplerState:sampler({kAddressClamp, kAddressClamp, filter, filter, kFilterPoint, 1}) atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [enc endEncoding];
    return true;
}
long MetalGpu::begin_scene() { return state().made ? kResultOk : kResultDeviceLost; }
long MetalGpu::end_scene() { return kResultOk; }
long MetalGpu::clear(uint32_t count, const GpuRect* rects, uint32_t flags, uint32_t argb, float z, uint32_t stencil)
{
    @autoreleasepool {
        std::lock_guard lock(state().mutex);
        if (!state().target)
            return kResultInvalidCall;
        if (count && !rects)
            return kResultInvalidCall;
        auto& s = state();
        const auto size = size_at(*s.target->image, s.target->level);
        GpuViewport vp{};
        get_viewport(&vp);
        const GpuRect viewport{int(std::min(vp.x, size.width)), int(std::min(vp.y, size.height)),
                               int(std::min<uint64_t>(uint64_t(vp.x) + vp.width, size.width)),
                               int(std::min<uint64_t>(uint64_t(vp.y) + vp.height, size.height))};
        const bool full =
            !viewport.left && !viewport.top && viewport.right == int(size.width) && viewport.bottom == int(size.height);
        if (!count && full)
            return pass(flags, argb, z, stencil) ? kResultOk : kResultFail;
        if (!flags || viewport.left >= viewport.right || viewport.top >= viewport.bottom)
            return kResultOk;
        const auto depth = compatible_depth() ? s.depth->image->texture.pixelFormat : MTLPixelFormatInvalid;
        auto p =
            pipeline(state_block(), s.target->image->texture.pixelFormat, depth, PassKind::clear, flags & kClearTarget);
        if (!p)
            return kResultFail;
        end_pass();
        auto enc = pass();
        if (!enc)
            return kResultFail;
        [enc setRenderPipelineState:p];
        [enc setDepthStencilState:depth_state(kCompareAlways, (flags & kClearDepth) && depth != MTLPixelFormatInvalid,
                                              (flags & kClearStencil) && depth == MTLPixelFormatDepth32Float_Stencil8)];
        [enc setStencilReferenceValue:stencil];
        [enc setViewport:(MTLViewport){0, 0, double(size.width), double(size.height), 0, 1}];
        [enc setVertexBytes:&z length:sizeof(z) atIndex:0];
        auto rgba = colour(argb);
        [enc setFragmentBytes:&rgba length:sizeof(rgba) atIndex:0];
        [enc setVisibilityResultMode:MTLVisibilityResultModeDisabled offset:0];
        for (unsigned i = 0; i < std::max(1u, count); ++i) {
            const auto& rect = count ? rects[i] : viewport;
            int x = std::max(viewport.left, rect.left), y = std::max(viewport.top, rect.top);
            int w = std::min(viewport.right, rect.right) - x, h = std::min(viewport.bottom, rect.bottom) - y;
            if (w <= 0 || h <= 0)
                continue;
            [enc setScissorRect:(MTLScissorRect){NSUInteger(x), NSUInteger(y), NSUInteger(w), NSUInteger(h)}];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        }
        end_pass();
        return kResultOk;
    }
}
long MetalGpu::present()
{
    @autoreleasepool {
        auto& s = state();
        std::lock_guard lock(s.mutex);
        if (!s.back)
            return kResultDeviceLost;
        end_pass();
        if (s.layer) {
            auto drawable = [s.layer nextDrawable];
            if (drawable) {
                auto src = s.back->image->texture;
                if (!draw_copy(src, 0, {0, 0, int(src.width), int(src.height)}, drawable.texture, 0,
                               {0, 0, int(drawable.texture.width), int(drawable.texture.height)}, true, true))
                    return kResultFail;
                [commands() presentDrawable:drawable];
                if (s.first_present) {
                    [commands() addCompletedHandler:^(id<MTLCommandBuffer> finished) {
                      if (finished.status == MTLCommandBufferStatusCompleted)
                          get_log("Metal: first frame rendered and submitted to the window");
                    }];
                    s.first_present = false;
                }
            }
        }
        flush(false);
        return kResultOk;
    }
}
void MetalGpu::set_gamma_ramp(const GpuGammaRamp& ramp)
{
    @autoreleasepool {
        auto& s = state();
        std::lock_guard lock(s.mutex);
        bool identity = true;
        std::array<std::array<uint8_t, 4>, kGpuGammaSteps> entries{};
        for (size_t i = 0; i < entries.size(); ++i) {
            for (size_t c = 0; c < 3; ++c) {
                entries[i][c] = ramp[c][i] >> 8;
                identity = identity && entries[i][c] == i;
            }
            entries[i][3] = 255;
        }
        if (identity) {
            s.gamma = nil;
            return;
        }
        auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                       width:entries.size()
                                                                      height:1
                                                                   mipmapped:NO];
        desc.storageMode = MTLStorageModeShared;
        auto texture = [s.device newTextureWithDescriptor:desc];
        if (!texture)
            return;
        [texture replaceRegion:MTLRegionMake2D(0, 0, entries.size(), 1)
                   mipmapLevel:0
                     withBytes:entries.data()
                   bytesPerRow:sizeof(entries)];
        s.gamma = texture;
    }
}
long MetalGpu::create_occlusion_query(GpuQuery** out)
{
    auto value = [state().device newBufferWithLength:8 options:MTLResourceStorageModeShared];
    *out = value ? new GpuQuery{{}, value, nil} : nullptr;
    return *out ? kResultOk : kResultFail;
}
long MetalGpu::begin_query(GpuQuery* q)
{
    std::lock_guard lock(state().mutex);
    if (!q || state().visibility)
        return kResultInvalidCall;
    end_pass();
    auto blit = [commands() blitCommandEncoder];
    if (!blit)
        return kResultFail;
    [blit fillBuffer:q->value range:NSMakeRange(0, 8) value:0];
    [blit endEncoding];
    state().visibility = q->value;
    q->submitted = nil;
    return kResultOk;
}
long MetalGpu::end_query(GpuQuery* q)
{
    std::lock_guard lock(state().mutex);
    if (!q || state().visibility != q->value)
        return kResultInvalidCall;
    end_pass();
    state().visibility = nil;
    q->submitted = commands();
    return kResultOk;
}
long MetalGpu::query_result(GpuQuery* q, void* out, uint32_t bytes, uint32_t)
{
    std::lock_guard lock(state().mutex);
    if (!q || !out || bytes != 4 || !q->submitted)
        return kResultInvalidCall;
    if (q->submitted.status == MTLCommandBufferStatusError)
        return kResultFail;
    if (q->submitted.status != MTLCommandBufferStatusCompleted)
        return kResultNotReady;
    uint64_t value = 0;
    std::memcpy(&value, q->value.contents, 8);
    *static_cast<uint32_t*>(out) = static_cast<uint32_t>(value);
    return kResultOk;
}
uint32_t MetalGpu::release_query(GpuQuery* q)
{
    std::lock_guard lock(state().mutex);
    return release(q);
}
} // namespace render::metal
