#include "gpu_metal/metal_gpu.h"
#include "gpu_metal/metal_state.h"
#include "gpu_metal/metal_formats.h"
#include <algorithm>
#include <bit>
#include <cstring>

namespace render::metal {
using namespace gpu_value;
namespace {
MTLPixelFormat pixel_format(uint32_t fmt)
{
    switch (fmt) {
    case kFormatDxt1:
        return MTLPixelFormatBC1_RGBA;
    case kFormatDxt3:
        return MTLPixelFormatBC2_RGBA;
    case kFormatDxt5:
        return MTLPixelFormatBC3_RGBA;
    case kFormatD16:
        return MTLPixelFormatDepth16Unorm;
    case kFormatD24X8:
        return MTLPixelFormatDepth32Float;
    case kFormatD24S8:
        return MTLPixelFormatDepth32Float_Stencil8;
    case kFormatA16B16G16R16F:
    case kFormatX16B16G16R16F:
        return MTLPixelFormatRGBA16Float;
    default:
        return format_layout(fmt).source_bytes ? MTLPixelFormatBGRA8Unorm : MTLPixelFormatInvalid;
    }
}

bool valid_rect(const GpuRect& r, GpuSize size)
{
    return r.left >= 0 && r.top >= 0 && r.right > r.left && r.bottom > r.top &&
           static_cast<uint32_t>(r.right) <= size.width && static_cast<uint32_t>(r.bottom) <= size.height;
}
GpuRect rect_of(GpuSize size) { return {0, 0, static_cast<int>(size.width), static_cast<int>(size.height)}; }

// Blit uploads and downloads on the rendering queue so animated texture updates are ordered with draws.
bool transfer(Image& image, uint32_t level, bool upload)
{
    @autoreleasepool {
        const auto layout = format_layout(image.desc.format);
        auto& lock = image.levels[level];
        const auto area = lock.area;
        const auto size = size_at(image, level);
        const unsigned cols = blocks(area.right - area.left, layout);
        const unsigned rows = blocks(area.bottom - area.top, layout);
        const unsigned cpu_pitch = blocks(size.width, layout) * layout.source_bytes;
        const unsigned gpu_pitch = (cols * layout.metal_bytes + 255u) & ~255u;
        const size_t byte_count = size_t(gpu_pitch) * rows;
        // Downloads fence the queue before the CPU reads; keep their storage separate from upload pages.
        Upload slice =
            upload ? allocate_upload(byte_count)
                   : Upload{[state().device newBufferWithLength:byte_count options:MTLResourceStorageModeShared], 0};
        if (!slice.buffer)
            return false;
        auto* staging = slice.bytes();
        auto* row = lock.bytes.data() + (area.top / layout.block_side) * cpu_pitch +
                    (area.left / layout.block_side) * layout.source_bytes;
        const auto origin = MTLOriginMake(area.left, area.top, 0);
        const auto extent = MTLSizeMake(area.right - area.left, area.bottom - area.top, 1);
        end_pass();
        auto blit = [commands() blitCommandEncoder];
        if (!blit)
            return false;
        if (upload) {
            for (unsigned y = 0; y < rows; ++y)
                upload_row(image.desc.format, row + y * cpu_pitch, staging + y * gpu_pitch, cols);
            [blit copyFromBuffer:slice.buffer
                       sourceOffset:slice.offset
                  sourceBytesPerRow:gpu_pitch
                sourceBytesPerImage:gpu_pitch * rows
                         sourceSize:extent
                          toTexture:image.texture
                   destinationSlice:0
                   destinationLevel:level
                  destinationOrigin:origin];
        } else {
            [blit copyFromTexture:image.texture
                             sourceSlice:0
                             sourceLevel:level
                            sourceOrigin:origin
                              sourceSize:extent
                                toBuffer:slice.buffer
                       destinationOffset:slice.offset
                  destinationBytesPerRow:gpu_pitch
                destinationBytesPerImage:gpu_pitch * rows];
        }
        [blit endEncoding];
        if (!upload) {
            if (!flush(true))
                return false;
            for (unsigned y = 0; y < rows; ++y)
                download_row(image.desc.format, staging + y * gpu_pitch, row + y * cpu_pitch, cols);
        }
        return true;
    }
}

long lock_image(Image& image, uint32_t level, GpuLockedRect* out, const GpuRect* area, uint32_t flags)
{
    *out = {};
    if (level >= image.levels.size())
        return kResultInvalidCall;
    auto& l = image.levels[level];
    const auto size = size_at(image, level);
    const auto layout = format_layout(image.desc.format);
    const auto r = area ? *area : rect_of(size);
    if (l.locked || !layout.source_bytes || !valid_rect(r, size) || r.left % layout.block_side ||
        r.top % layout.block_side || (r.right % layout.block_side && r.right != size.width) ||
        (r.bottom % layout.block_side && r.bottom != size.height)) {
        return kResultInvalidCall;
    }
    const unsigned pitch = blocks(size.width, layout) * layout.source_bytes;
    l.bytes.resize(static_cast<size_t>(pitch) * blocks(size.height, layout));
    l.read_only = (flags & kLockReadOnly) != 0;
    // A lock with flags zero permits reads too. Preserve earlier CPU writes, and read back targets
    // rendered or copied on the GPU since their last CPU access.
    if (l.read_only || (l.gpu_modified && !(flags & kLockDiscard))) {
        l.area = rect_of(size);
        if (!transfer(image, level, false))
            return kResultFail;
    }
    l.gpu_modified = false;
    l.area = r;
    l.locked = true;
    *out = {.pitch = static_cast<int32_t>(pitch),
            .bits = l.bytes.data() + (r.top / layout.block_side) * pitch +
                    (r.left / layout.block_side) * layout.source_bytes};
    return kResultOk;
}
long unlock_image(Image& image, uint32_t level)
{
    if (level >= image.levels.size() || !image.levels[level].locked)
        return kResultInvalidCall;
    auto& l = image.levels[level];
    l.locked = false;
    const bool ok = l.read_only || transfer(image, level, true);

    return ok ? kResultOk : kResultFail;
}

long make_surface(const GpuSurfaceDesc& desc, GpuSurface** out, bool depth)
{
    *out = nullptr;
    if (desc.samples > 1)
        return kResultInvalidCall;
    auto image = make_image(
        {.width = desc.width, .height = desc.height, .levels = 1, .usage = kUsageRenderTarget, .format = desc.format},
        depth);
    if (!image)
        return kResultFail;
    *out = new GpuSurface{{}, std::move(image), 0};
    return kResultOk;
}

template <class T>
long make_buffer(uint32_t bytes, T** out)
{
    *out = nullptr;
    if (!bytes)
        return kResultInvalidCall;
    auto data = [state().device newBufferWithLength:bytes options:MTLResourceStorageModeShared];
    if (!data)
        return kResultFail;
    *out = new T{};
    (*out)->data = data;
    return kResultOk;
}
long lock_buffer(Buffer* buf, uint32_t offset, uint32_t bytes, void** out, uint32_t flags)
{
    *out = nullptr;
    if (!buf || buf->locked || offset >= buf->data.length || bytes > buf->data.length - offset)
        return kResultInvalidCall;
    if (buf->used && !(flags & (kLockNoOverwrite | kLockReadOnly))) {
        auto copy = [state().device newBufferWithLength:buf->data.length options:MTLResourceStorageModeShared];
        if (!copy)
            return kResultFail;
        if (!(flags & kLockDiscard))
            std::memcpy(copy.contents, buf->data.contents, buf->data.length);
        buf->data = copy; // Command buffers retain the previous version until the GPU has consumed it.
        buf->used = false;
    }
    *out = static_cast<uint8_t*>(buf->data.contents) + offset;
    buf->locked = true;
    return kResultOk;
}
long unlock_buffer(Buffer* buf)
{
    if (!buf || !buf->locked)
        return kResultInvalidCall;
    buf->locked = false;
    return kResultOk;
}
} // namespace

GpuSize size_at(const Image& image, uint32_t level)
{
    return {std::max(1u, image.desc.width >> level), std::max(1u, image.desc.height >> level)};
}
std::shared_ptr<Image> make_image(GpuTextureDesc desc, bool depth)
{
    @autoreleasepool {
        const auto fmt = pixel_format(desc.format);
        if (!desc.width || !desc.height || desc.width > 16384 || desc.height > 16384 || fmt == MTLPixelFormatInvalid)
            return {};
        if (format_layout(desc.format).block_side == 4 && !state().device.supportsBCTextureCompression)
            return {};
        const unsigned chain = std::bit_width(std::max(desc.width, desc.height));
        desc.levels = desc.levels ? std::min(chain, desc.levels) : chain;
        auto tex = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:fmt
                                                                      width:desc.width
                                                                     height:desc.height
                                                                  mipmapped:NO];
        tex.mipmapLevelCount = desc.levels;
        tex.storageMode = MTLStorageModePrivate;
        tex.usage = MTLTextureUsageShaderRead;
        if (desc.usage & 3 || depth)
            tex.usage |= MTLTextureUsageRenderTarget;
        auto image = std::make_shared<Image>();
        image->texture = [state().device newTextureWithDescriptor:tex];
        if (!image->texture)
            return {};
        image->desc = desc;
        image->levels.resize(desc.levels);
        return image;
    }
}
bool allocate_targets()
{
    auto& s = state();
    GpuSurface* colour = nullptr;
    GpuSurface* depth = nullptr;
    GpuSurfaceDesc desc{.width = s.settings.width, .height = s.settings.height, .format = s.settings.colour_format};
    if (make_surface(desc, &colour, false) < 0)
        return false;
    desc.format = s.settings.depth_format;
    if (make_surface(desc, &depth, true) < 0) {
        release(colour);
        return false;
    }
    bind(s.target, colour);
    bind(s.depth, depth);
    release(s.back);
    release(s.default_depth);
    s.back = colour;
    s.default_depth = depth;
    return true;
}
long MetalGpu::create_texture(const GpuTextureDesc& desc, GpuTexture** out)
{
    *out = nullptr;
    auto img = make_image(desc);
    if (!img)
        return kResultInvalidCall;
    *out = new GpuTexture{{}, std::move(img)};
    return kResultOk;
}
long MetalGpu::lock_texture(GpuTexture* tex, uint32_t l, GpuLockedRect* out, const GpuRect* area, uint32_t flags)
{
    std::lock_guard lock(state().mutex);
    return tex ? lock_image(*tex->image, l, out, area, flags) : kResultInvalidCall;
}
long MetalGpu::unlock_texture(GpuTexture* tex, uint32_t l)
{
    std::lock_guard lock(state().mutex);
    return tex ? unlock_image(*tex->image, l) : kResultInvalidCall;
}
long MetalGpu::texture_surface(GpuTexture* tex, uint32_t l, GpuSurface** out)
{
    *out = nullptr;
    if (!tex || l >= tex->image->desc.levels)
        return kResultInvalidCall;
    *out = new GpuSurface{{}, tex->image, l};
    return kResultOk;
}
long MetalGpu::texture_level_size(GpuTexture* tex, uint32_t l, GpuSize* out)
{
    if (!tex || l >= tex->image->desc.levels)
        return kResultInvalidCall;
    *out = size_at(*tex->image, l);
    return kResultOk;
}
long MetalGpu::texture_level_desc(GpuTexture* tex, uint32_t l, GpuLevelDesc* out)
{
    GpuSize size;
    if (texture_level_size(tex, l, &size) < 0)
        return kResultInvalidCall;
    *out = {size.width, size.height, tex->image->desc.format};
    return kResultOk;
}
uint32_t MetalGpu::texture_level_count(GpuTexture* tex) { return tex ? tex->image->desc.levels : 0; }
uint32_t MetalGpu::release_texture(GpuTexture* t)
{
    std::lock_guard lock(state().mutex);
    return release(t);
}
long MetalGpu::create_vertex_buffer(uint32_t bytes, uint32_t, uint32_t, uint32_t, GpuVertexBuffer** out)
{
    return make_buffer(bytes, out);
}
long MetalGpu::create_index_buffer(uint32_t bytes, uint32_t, uint32_t format, uint32_t, GpuIndexBuffer** out)
{
    if (format != kFormatIndex16 && format != 102) {
        *out = nullptr;
        return kResultInvalidCall;
    }
    const auto result = make_buffer(bytes, out);
    if (*out)
        (*out)->format = format;
    return result;
}
long MetalGpu::lock_vertex_buffer(GpuVertexBuffer* b, uint32_t at, uint32_t n, void** out, uint32_t flags)
{
    std::lock_guard lock(state().mutex);
    return lock_buffer(b, at, n, out, flags);
}
long MetalGpu::unlock_vertex_buffer(GpuVertexBuffer* b)
{
    std::lock_guard lock(state().mutex);
    return unlock_buffer(b);
}
long MetalGpu::lock_index_buffer(GpuIndexBuffer* b, uint32_t at, uint32_t n, void** out, uint32_t flags)
{
    std::lock_guard lock(state().mutex);
    return lock_buffer(b, at, n, out, flags);
}
long MetalGpu::unlock_index_buffer(GpuIndexBuffer* b)
{
    std::lock_guard lock(state().mutex);
    return unlock_buffer(b);
}
uint32_t MetalGpu::release_vertex_buffer(GpuVertexBuffer* b)
{
    std::lock_guard lock(state().mutex);
    return release(b);
}
uint32_t MetalGpu::retain_vertex_buffer(GpuVertexBuffer* b)
{
    std::lock_guard lock(state().mutex);
    retain(b);
    return b ? b->refs : 0;
}
uint32_t MetalGpu::release_index_buffer(GpuIndexBuffer* b)
{
    std::lock_guard lock(state().mutex);
    return release(b);
}
long MetalGpu::set_indices(GpuIndexBuffer* b)
{
    std::lock_guard lock(state().mutex);
    bind(state().bound.indices, b);
    return kResultOk;
}
long MetalGpu::get_indices(GpuIndexBuffer** out)
{
    std::lock_guard lock(state().mutex);
    *out = retain(state().bound.indices);
    return kResultOk;
}
long MetalGpu::set_stream_source(uint32_t n, GpuVertexBuffer* b, uint32_t offset, uint32_t stride)
{
    std::lock_guard lock(state().mutex);
    if (n >= kStreams || (b && offset >= b->data.length))
        return kResultInvalidCall;
    auto& source = state().bound.sources[n];
    bind(source.buffer, b);
    source.offset = offset;
    source.stride = stride;
    return kResultOk;
}
long MetalGpu::get_stream_source(uint32_t n, GpuVertexBuffer** out, uint32_t* at, uint32_t* stride)
{
    std::lock_guard lock(state().mutex);
    if (n >= kStreams)
        return kResultInvalidCall;
    const auto& source = state().bound.sources[n];
    *out = retain(source.buffer);
    *at = source.offset;
    *stride = source.stride;
    return kResultOk;
}
long MetalGpu::create_render_target(const GpuSurfaceDesc& desc, GpuSurface** out)
{
    return make_surface(desc, out, false);
}
long MetalGpu::create_depth_surface(const GpuSurfaceDesc& desc, GpuSurface** out)
{
    return make_surface(desc, out, true);
}
long MetalGpu::create_offscreen_surface(uint32_t w, uint32_t h, uint32_t fmt, uint32_t, GpuSurface** out)
{
    return make_surface({.width = w, .height = h, .format = fmt}, out, false);
}
long MetalGpu::set_render_target(uint32_t n, GpuSurface* surface)
{
    if (n)
        return kResultInvalidCall;
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (!surface)
        surface = s.back;
    if (s.target != surface) {
        end_pass();
        bind(s.target, surface);
        if (surface) {
            const auto size = size_at(*surface->image, surface->level);
            set_viewport({.width = size.width, .height = size.height, .max_z = 1});
        }
    }
    return kResultOk;
}
long MetalGpu::set_depth_surface(GpuSurface* surface)
{
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (s.depth != surface) {
        end_pass();
        bind(s.depth, surface);
    }
    return kResultOk;
}
long MetalGpu::render_target(uint32_t n, GpuSurface** out)
{
    std::lock_guard lock(state().mutex);
    *out = n ? nullptr : retain(state().target);
    return *out ? kResultOk : kResultNotFound;
}
long MetalGpu::depth_surface(GpuSurface** out)
{
    std::lock_guard lock(state().mutex);
    *out = retain(state().depth);
    return *out ? kResultOk : kResultNotFound;
}
long MetalGpu::back_buffer(GpuSurface** out)
{
    std::lock_guard lock(state().mutex);
    *out = retain(state().back);
    return *out ? kResultOk : kResultNotFound;
}
uint32_t MetalGpu::release_surface(GpuSurface* s)
{
    std::lock_guard lock(state().mutex);
    return release(s);
}
long MetalGpu::surface_desc(GpuSurface* s, GpuSurfaceDesc* out)
{
    if (!s)
        return kResultInvalidCall;
    const auto size = size_at(*s->image, s->level);
    *out = {.width = size.width, .height = size.height, .format = s->image->desc.format};
    return kResultOk;
}
long MetalGpu::lock_surface(GpuSurface* s, GpuLockedRect* out, const GpuRect* area, uint32_t flags)
{
    std::lock_guard lock(state().mutex);
    return s ? lock_image(*s->image, s->level, out, area, flags) : kResultInvalidCall;
}
long MetalGpu::unlock_surface(GpuSurface* s)
{
    std::lock_guard lock(state().mutex);
    return s ? unlock_image(*s->image, s->level) : kResultInvalidCall;
}
long copy_image(GpuSurface* src, const GpuRect* a, GpuSurface* dst, const GpuRect* b, bool linear)
{
    @autoreleasepool {
        if (!src || !dst)
            return kResultInvalidCall;
        auto from = size_at(*src->image, src->level), to = size_at(*dst->image, dst->level);
        GpuRect r = a ? *a : rect_of(from), t = b ? *b : rect_of(to);
        if (!valid_rect(r, from) || !valid_rect(t, to))
            return kResultInvalidCall;
        if (src->image == dst->image && src->level == dst->level) {
            return std::memcmp(&r, &t, sizeof(r)) == 0 ? kResultOk : kResultInvalidCall;
        }
        end_pass();
        dst->image->levels[dst->level].gpu_modified = true;
        if (r.right - r.left == t.right - t.left && r.bottom - r.top == t.bottom - t.top &&
            src->image->texture.pixelFormat == dst->image->texture.pixelFormat) {
            auto blit = [commands() blitCommandEncoder];
            if (!blit)
                return kResultFail;
            [blit copyFromTexture:src->image->texture
                      sourceSlice:0
                      sourceLevel:src->level
                     sourceOrigin:MTLOriginMake(r.left, r.top, 0)
                       sourceSize:MTLSizeMake(r.right - r.left, r.bottom - r.top, 1)
                        toTexture:dst->image->texture
                 destinationSlice:0
                 destinationLevel:dst->level
                destinationOrigin:MTLOriginMake(t.left, t.top, 0)];
            [blit endEncoding];
            return kResultOk;
        }
        return draw_copy(src->image->texture, src->level, r, dst->image->texture, dst->level, t, linear) ? kResultOk
                                                                                                         : kResultFail;
    }
}
long MetalGpu::copy_surface(GpuSurface* src, const GpuRect* a, GpuSurface* dst, const GpuRect* b, uint32_t filter)
{
    std::lock_guard lock(state().mutex);
    return copy_image(src, a, dst, b, filter == kFilterLinear);
}
long MetalGpu::read_render_target(GpuSurface* src, GpuSurface* dst)
{
    return copy_surface(src, nullptr, dst, nullptr, kFilterNone);
}
long MetalGpu::read_front_buffer(GpuSurface* dst)
{
    std::lock_guard lock(state().mutex);
    return copy_image(state().back, nullptr, dst, nullptr, false);
}
long MetalGpu::display_size(GpuSize* out)
{
    if (!state().back)
        return kResultInvalidCall;
    *out = size_at(*state().back->image, 0);
    return kResultOk;
}
} // namespace render::metal
