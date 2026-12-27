#include "gles_state.h"
#include "render_mobile/world.h"
#include "gles_gpu.h"
#include "gpu_metal/metal_formats.h"
#include "engine/gfx/texel_decode.h"
#include <bit>
#include <atomic>
namespace render::gles {
using namespace gpu_value;
using render::metal::blocks;
using render::metal::format_layout;
Gpu& gpu()
{
    static GlesGpu renderer;
    return renderer;
}
State& state()
{
    static State instance;
    return instance;
}
namespace {
bool valid_rect(const GpuRect& r, GpuSize size)
{
    return r.left >= 0 && r.top >= 0 && r.right > r.left && r.bottom > r.top &&
           static_cast<uint32_t>(r.right) <= size.width && static_cast<uint32_t>(r.bottom) <= size.height;
}
GpuRect rect_of(GpuSize size) { return {0, 0, static_cast<int>(size.width), static_cast<int>(size.height)}; }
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

    if (!l.read_only) {
#ifdef IPAD_WORLD_ATLAS
        ++image.atlasVersion;
#endif
        image.dirty = true;
    }
    return kResultOk;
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

long make_buffer(uint32_t bytes, uint32_t usage, T** out)
{
    *out = new T;
    (*out)->data.resize(bytes);
    (*out)->dynamic = (usage & kUsageDynamic) != 0;
    return kResultOk;
}
long lock_buffer(Buffer* buf, uint32_t offset, uint32_t bytes, void** out, uint32_t flags)
{
    if (!buf || buf->locked || offset >= buf->data.size() || bytes > buf->data.size() - offset)
        return kResultInvalidCall;
    buf->locked = true;
    if (!(flags & kLockReadOnly)) {
        static std::atomic<uint64_t> revision{1};
        buf->revision = revision.fetch_add(1, std::memory_order_relaxed);
        buf->dirty = true;
    }
    *out = buf->data.data() + offset;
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

    if (!desc.width || !desc.height || desc.width > 4096 || desc.height > 4096)
        return {};
    const unsigned chain = std::bit_width(std::max(desc.width, desc.height));
    desc.levels = desc.levels ? std::min(chain, desc.levels) : chain;

    auto image = std::make_shared<Image>();
    image->desc = desc;
    image->levels.resize(desc.levels);
    return image;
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
    restore_drawable_depth();
    bind(s.target, colour);
    bind(s.depth, depth);
    release(s.back);
    release(s.default_depth);
    s.back = colour;
    s.default_depth = depth;
    return true;
}
long GlesGpu::create_texture(const GpuTextureDesc& desc, GpuTexture** out)
{
    *out = nullptr;
    auto img = make_image(desc);
    if (!img)
        return kResultInvalidCall;
    *out = new GpuTexture{{}, std::move(img)};
    return kResultOk;
}
long GlesGpu::lock_texture(GpuTexture* tex, uint32_t l, GpuLockedRect* out, const GpuRect* area, uint32_t flags)
{
    std::lock_guard lock(state().mutex);
    return tex ? lock_image(*tex->image, l, out, area, flags) : kResultInvalidCall;
}
long GlesGpu::unlock_texture(GpuTexture* tex, uint32_t l)
{
    std::lock_guard lock(state().mutex);
    return tex ? unlock_image(*tex->image, l) : kResultInvalidCall;
}
long GlesGpu::texture_surface(GpuTexture* tex, uint32_t l, GpuSurface** out)
{
    *out = nullptr;
    if (!tex || l >= tex->image->desc.levels)
        return kResultInvalidCall;
    *out = new GpuSurface{{}, tex->image, l};
    return kResultOk;
}
long GlesGpu::texture_level_size(GpuTexture* tex, uint32_t l, GpuSize* out)
{
    if (!tex || l >= tex->image->desc.levels)
        return kResultInvalidCall;
    *out = size_at(*tex->image, l);
    return kResultOk;
}
long GlesGpu::texture_level_desc(GpuTexture* tex, uint32_t l, GpuLevelDesc* out)
{
    GpuSize size;
    if (texture_level_size(tex, l, &size) < 0)
        return kResultInvalidCall;
    *out = {size.width, size.height, tex->image->desc.format};
    return kResultOk;
}
uint32_t GlesGpu::texture_level_count(GpuTexture* tex) { return tex ? tex->image->desc.levels : 0; }
uint32_t GlesGpu::release_texture(GpuTexture* t)
{
    std::lock_guard lock(state().mutex);
    return release(t);
}
long GlesGpu::create_vertex_buffer(uint32_t bytes, uint32_t usage, uint32_t, uint32_t, GpuVertexBuffer** out)
{
    return make_buffer(bytes, usage, out);
}
long GlesGpu::create_index_buffer(uint32_t bytes, uint32_t usage, uint32_t format, uint32_t, GpuIndexBuffer** out)
{
    if (format != kFormatIndex16 && format != 102) {
        *out = nullptr;
        return kResultInvalidCall;
    }
    const auto result = make_buffer(bytes, usage, out);
    if (*out)
        (*out)->format = format;
    return result;
}
long GlesGpu::lock_vertex_buffer(GpuVertexBuffer* b, uint32_t at, uint32_t n, void** out, uint32_t flags)
{
    std::lock_guard lock(state().mutex);
    return lock_buffer(b, at, n, out, flags);
}
long GlesGpu::unlock_vertex_buffer(GpuVertexBuffer* b)
{
    std::lock_guard lock(state().mutex);
    return unlock_buffer(b);
}
long GlesGpu::lock_index_buffer(GpuIndexBuffer* b, uint32_t at, uint32_t n, void** out, uint32_t flags)
{
    std::lock_guard lock(state().mutex);
    return lock_buffer(b, at, n, out, flags);
}
long GlesGpu::unlock_index_buffer(GpuIndexBuffer* b)
{
    std::lock_guard lock(state().mutex);
    return unlock_buffer(b);
}
uint32_t GlesGpu::release_vertex_buffer(GpuVertexBuffer* b)
{
    std::lock_guard lock(state().mutex);
    return release(b);
}
uint32_t GlesGpu::retain_vertex_buffer(GpuVertexBuffer* b)
{
    std::lock_guard lock(state().mutex);
    retain(b);
    return b ? b->refs : 0;
}
uint32_t GlesGpu::release_index_buffer(GpuIndexBuffer* b)
{
    std::lock_guard lock(state().mutex);
    return release(b);
}
long GlesGpu::set_indices(GpuIndexBuffer* b)
{
    std::lock_guard lock(state().mutex);
    bind(state().bound.indices, b);
    return kResultOk;
}
long GlesGpu::get_indices(GpuIndexBuffer** out)
{
    std::lock_guard lock(state().mutex);
    *out = retain(state().bound.indices);
    return kResultOk;
}
long GlesGpu::set_stream_source(uint32_t n, GpuVertexBuffer* b, uint32_t offset, uint32_t stride)
{
    std::lock_guard lock(state().mutex);
    if (n >= kStreams || (b && offset >= b->data.size()))
        return kResultInvalidCall;
    auto& source = state().bound.sources[n];
    bind(source.buffer, b);
    source.offset = offset;
    source.stride = stride;
    return kResultOk;
}
long GlesGpu::get_stream_source(uint32_t n, GpuVertexBuffer** out, uint32_t* at, uint32_t* stride)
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
long GlesGpu::create_render_target(const GpuSurfaceDesc& desc, GpuSurface** out)
{
    return make_surface(desc, out, false);
}
long GlesGpu::create_depth_surface(const GpuSurfaceDesc& desc, GpuSurface** out)
{
    return make_surface(desc, out, true);
}
long GlesGpu::create_offscreen_surface(uint32_t w, uint32_t h, uint32_t fmt, uint32_t, GpuSurface** out)
{
    return make_surface({.width = w, .height = h, .format = fmt}, out, false);
}
long GlesGpu::set_render_target(uint32_t n, GpuSurface* surface)
{
    if (n)
        return kResultInvalidCall;
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (!surface)
        surface = s.back;
    if (s.target != surface) {
        finish_target();
        ++mobile::stats.switches;
        bind(s.target, surface);
        if (surface) {
            const auto size = size_at(*surface->image, surface->level);
            set_viewport({.width = size.width, .height = size.height, .max_z = 1});
        }
    }
    return kResultOk;
}
long GlesGpu::set_depth_surface(GpuSurface* surface)
{
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (s.depth != surface) {
        finish_target();
        bind(s.depth, surface);
    }
    return kResultOk;
}
long GlesGpu::render_target(uint32_t n, GpuSurface** out)
{
    std::lock_guard lock(state().mutex);
    *out = n ? nullptr : retain(state().target);
    return *out ? kResultOk : kResultNotFound;
}
long GlesGpu::depth_surface(GpuSurface** out)
{
    std::lock_guard lock(state().mutex);
    *out = retain(state().depth);
    return *out ? kResultOk : kResultNotFound;
}
long GlesGpu::back_buffer(GpuSurface** out)
{
    std::lock_guard lock(state().mutex);
    *out = retain(state().back);
    return *out ? kResultOk : kResultNotFound;
}
uint32_t GlesGpu::release_surface(GpuSurface* s)
{
    std::lock_guard lock(state().mutex);
    return release(s);
}
long GlesGpu::surface_desc(GpuSurface* s, GpuSurfaceDesc* out)
{
    if (!s)
        return kResultInvalidCall;
    const auto size = size_at(*s->image, s->level);
    *out = {.width = size.width, .height = size.height, .format = s->image->desc.format};
    return kResultOk;
}
long GlesGpu::lock_surface(GpuSurface* s, GpuLockedRect* out, const GpuRect* area, uint32_t flags)
{
    std::lock_guard lock(state().mutex);
    return s ? lock_image(*s->image, s->level, out, area, flags) : kResultInvalidCall;
}
long GlesGpu::unlock_surface(GpuSurface* s)
{
    std::lock_guard lock(state().mutex);
    return s ? unlock_image(*s->image, s->level) : kResultInvalidCall;
}
long GlesGpu::display_size(GpuSize* out)
{
    if (!state().back)
        return kResultInvalidCall;
    *out = size_at(*state().back->image, 0);
    return kResultOk;
}
void copy_bindings(Bindings& to, const Bindings& from)
{
    for (size_t i = 0; i < to.sources.size(); ++i) {
        bind(to.sources[i].buffer, from.sources[i].buffer);
        to.sources[i].stride = from.sources[i].stride;
        to.sources[i].offset = from.sources[i].offset;
    }
    bind(to.indices, from.indices);
    bind(to.pixel, from.pixel);
    for (size_t i = 0; i < to.textures.size(); ++i)
        bind(to.textures[i], from.textures[i]);
}
long GlesGpu::get_render_state(GpuRenderState st, uint32_t* value)
{
    *value = state_block().render_state(st);
    return kResultOk;
}
long GlesGpu::get_stage_state(uint32_t stage, GpuStageState st, uint32_t* value)
{
    *value = state_block().stage_state(stage, st);
    return kResultOk;
}
long GlesGpu::get_sampler_state(uint32_t sampler, GpuSamplerState st, uint32_t* value)
{
    *value = state_block().sampler_state(sampler, st);
    return kResultOk;
}
long GlesGpu::get_transform(GpuTransform t, float* value)
{
    const unsigned n = static_cast<unsigned>(t);
    unsigned slot;
    if (t == GpuTransform::kWorld)
        slot = 0;
    else if (t == GpuTransform::kView)
        slot = 1;
    else if (t == GpuTransform::kProjection)
        slot = 2;
    else if (n >= 16 && n < 16 + kGpuStageCount)
        slot = 3 + n - 16;
    else
        return kResultInvalidCall;
    std::ranges::copy(state_block().transforms[slot], value);
    return kResultOk;
}
long GlesGpu::get_viewport(GpuViewport* out)
{
    *out = state_block().viewport;
    auto* target = state().target;
    if (out->width == 0 && target) {
        const auto size = size_at(*target->image, target->level);
        *out = {.width = size.width, .height = size.height, .max_z = 1};
    }
    return kResultOk;
}
long GlesGpu::get_vertex_format(uint32_t* fvf)
{
    *fvf = state_block().vertex_format;
    return kResultOk;
}
long GlesGpu::get_vertex_shader(GpuVertexShader** out)
{
    *out = state_block().vertex_shader;
    return kResultOk;
}
long GlesGpu::get_pixel_shader(GpuPixelShader** out)
{
    std::lock_guard lock(state().mutex);
    *out = retain(state().bound.pixel);
    return kResultOk;
}
long GlesGpu::create_pixel_shader(const char* source, uint32_t bytes, GpuPixelShader** out)
{
    *out = nullptr;
    auto program = classify_pixel_shader({source, bytes});
    if (!program.known)
        return kResultInvalidCall;
    *out = new GpuPixelShader{{}, program};
    return kResultOk;
}
uint32_t GlesGpu::release_pixel_shader(GpuPixelShader* shader)
{
    std::lock_guard lock(state().mutex);
    return release(shader);
}
long GlesGpu::send_texture(uint32_t n, GpuTexture* texture)
{
    if (n >= kGpuSamplerCount)
        return kResultInvalidCall;
    std::lock_guard lock(state().mutex);
    bind(state().bound.textures[n], texture);
    return kResultOk;
}
long GlesGpu::send_pixel_shader(GpuPixelShader* shader)
{
    std::lock_guard lock(state().mutex);
    bind(state().bound.pixel, shader);
    return kResultOk;
}
long GlesGpu::send_save_state(void** out)
{
    std::lock_guard lock(state().mutex);
    auto* saved = new Bindings;
    copy_bindings(*saved, state().bound);
    *out = saved;
    return kResultOk;
}
long GlesGpu::send_restore_state(void* saved)
{
    std::lock_guard lock(state().mutex);
    copy_bindings(state().bound, *static_cast<Bindings*>(saved));
    return kResultOk;
}
uint32_t GlesGpu::send_release_saved_state(void* ptr)
{
    std::lock_guard lock(state().mutex);
    auto* saved = static_cast<Bindings*>(ptr);
    copy_bindings(*saved, {});
    delete saved;
    return 0;
}
// Gpu already recorded these values. The native pipeline reads them at draw time.
long GlesGpu::send_render_state(GpuRenderState, uint32_t) { return kResultOk; }
long GlesGpu::send_stage_state(uint32_t, GpuStageState, uint32_t) { return kResultOk; }
long GlesGpu::send_sampler_state(uint32_t, GpuSamplerState, uint32_t) { return kResultOk; }
long GlesGpu::send_vertex_format(uint32_t) { return kResultOk; }
long GlesGpu::send_pixel_constants(uint32_t, const float*, uint32_t) { return kResultOk; }
long GlesGpu::send_vertex_shader(GpuVertexShader*) { return kResultOk; }
long GlesGpu::send_vertex_constants(uint32_t, const float*, uint32_t) { return kResultOk; }
long GlesGpu::send_material(const GpuMaterial&) { return kResultOk; }
long GlesGpu::send_light(uint32_t, const GpuLight&) { return kResultOk; }
long GlesGpu::send_light_enabled(uint32_t, bool) { return kResultOk; }
long GlesGpu::send_transform(GpuTransform, const float*) { return kResultOk; }
long GlesGpu::send_viewport(const GpuViewport&) { return kResultOk; }
long GlesGpu::test_cooperative_level() { return state().made ? kResultOk : kResultDeviceLost; }
} // namespace render::gles
