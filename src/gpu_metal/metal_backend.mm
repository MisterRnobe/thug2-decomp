#include "gpu_metal/gpu_metal.h"
#include "gpu_metal/metal_gpu.h"
#include "gpu_metal/metal_state.h"
#include "platform/run_log.h"
#include "shader_source.h"
#include <algorithm>
#include <cstdio>
#include <atomic>

namespace render::metal {
using namespace gpu_value;

State& state()
{
    static State s;
    return s;
}

Gpu& gpu()
{
    static MetalGpu instance;
    return instance;
}

bool attach_window(SDL_Window* window)
{
    auto& s = state();
    s.view = SDL_Metal_CreateView(window);
    if (s.view)
        s.layer = (__bridge CAMetalLayer*)SDL_Metal_GetLayer(s.view);
    return s.layer != nil;
}

void detach_window()
{
    auto& s = state();
    s.layer = nil;
    if (s.view)
        SDL_Metal_DestroyView(s.view);
    s.view = nullptr;
}

void end_pass()
{
    auto& s = state();
    [s.encoder endEncoding];
    s.encoder = nil;
}

id<MTLCommandBuffer> commands()
{
    auto& s = state();
    if (!s.command)
        s.command = [s.queue commandBuffer];
    return s.command;
}

bool flush(bool wait)
{
    auto& s = state();
    end_pass();
    // An empty command buffer also fences previously submitted work on this queue.
    id<MTLCommandBuffer> cmd = wait ? commands() : s.command;
    if (!cmd)
        return !wait;
    if (!wait) {
        [cmd addCompletedHandler:^(id<MTLCommandBuffer> finished) {
          static std::atomic<bool> reported{};
          if (finished.status == MTLCommandBufferStatusError && !reported.exchange(true))
              get_log("Metal: GPU command failed: %s", finished.error.localizedDescription.UTF8String);
        }];
    }
    [cmd commit];
    s.command = nil;
    s.upload_page = nil;
    s.upload_offset = s.staged_bytes = 0;
    if (wait) {
        [cmd waitUntilCompleted];
        if (cmd.status != MTLCommandBufferStatusCompleted) {
            get_log("Metal: %s", cmd.error.localizedDescription.UTF8String);
            return false;
        }
    }
    return true;
}

// A command buffer retains each page used by its draws or blits until the GPU finishes.
Upload allocate_upload(size_t length)
{
    auto& s = state();
    if (!length || length > s.device.maxBufferLength)
        return {};
    constexpr size_t page_bytes = 1024 * 1024;
    if (s.command && !s.visibility && s.staged_bytes >= 16 * page_bytes)
        flush(false);
    const auto at = (s.upload_offset + 255) & ~size_t{255};
    if (!s.upload_page || at > s.upload_page.length || length > s.upload_page.length - at) {
        s.upload_page = [s.device newBufferWithLength:std::max(page_bytes, length)
                                              options:MTLResourceStorageModeShared];
        s.upload_offset = 0;
    } else {
        s.upload_offset = at;
    }
    if (!s.upload_page)
        return {};
    Upload slice{s.upload_page, s.upload_offset};
    s.upload_offset += length;
    s.staged_bytes += length;
    return slice;
}

namespace {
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

class MetalContext final : public GpuContext {
public:
    bool create_instance() override
    {
        auto& s = state();
        s.device = MTLCreateSystemDefaultDevice();
        if (!s.device)
            get_log("Metal: no device available");
        return s.device != nil;
    }
    bool adapter_ready() override { return state().device != nil; }
    uint32_t sample_quality_levels(const GpuSampleQuery&) override { return 0; }
    void configure(const GpuSettings& settings) override { state().settings = settings; }

    long create_device(const GpuDeviceRequest& request) override
    {
        @autoreleasepool {
            auto& s = state();
            std::lock_guard lock(s.mutex);
            if (!s.device || s.made || request.samples > 1)
                return kResultInvalidCall;
            s.settings.width = request.width;
            s.settings.height = request.height;
            s.settings.samples = s.settings.sample_quality = 0;
            s.queue = [s.device newCommandQueue];
            NSError* error = nil;
            s.library = [s.device newLibraryWithSource:[NSString stringWithUTF8String:kShaderSource]
                                               options:nil
                                                 error:&error];
            if (!s.library || !s.queue) {
                get_log("Metal: could not initialize shaders or queue: %s",
                        error.localizedDescription.UTF8String ?: "");
                return kResultFail;
            }
            s.layer.device = s.device;
            s.layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
            s.layer.displaySyncEnabled = s.settings.vsync;
            auto white = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                            width:1
                                                                           height:1
                                                                        mipmapped:NO];
            white.storageMode = MTLStorageModeShared;
            s.white = [s.device newTextureWithDescriptor:white];
            uint32_t solid = 0xffffffff;
            [s.white replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 withBytes:&solid bytesPerRow:4];
            if (!s.white || !allocate_targets())
                return kResultFail;
            std::snprintf(s.adapter.description.data(), s.adapter.description.size(), "%s", s.device.name.UTF8String);
            std::snprintf(s.adapter.driver.data(), s.adapter.driver.size(), "Metal");
            gpu().reset_state_block();
            s.made = true;
            s.first_present = true;
            get_log("Metal: %s, %u x %u", s.device.name.UTF8String, request.width, request.height);
            return kResultOk;
        }
    }
    GpuSettings settings() const override { return state().settings; }
    const GpuAdapterInfo& adapter() const override { return state().adapter; }
    bool depth_textures_supported() override { return true; }
    GpuCaps caps() override
    {
        return {.pixel_shaders_1_1 = true,
                .stream_offset = true,
                .max_anisotropy = 16,
                .min_filter_anisotropic = true,
                .border_addressing = true,
                .blend_factor = true};
    }
    bool device_made() const override { return state().made; }
    void mark_ready() override { state().ready = state().made; }
    bool ready() const override { return state().ready; }
    bool loses_device_objects() const override { return false; }
    bool reset() override
    {
        auto& s = state();
        std::lock_guard lock(s.mutex);
        if (!s.made || !flush(true) || !allocate_targets())
            return false;
        clear_bindings();
        gpu().reset_state_block();
        return true;
    }
    void set_back_buffer_size(const GpuBackBufferSize& size) override
    {
        state().settings.width = size.width;
        state().settings.height = size.height;
    }
    void set_multisample(uint32_t, uint32_t) override {}
    void set_windowed(bool windowed) override { state().settings.windowed = windowed; }
    bool set_present_mode(uint32_t mode) override
    {
        auto& s = state();
        s.settings.present_mode = mode;
        s.settings.vsync = mode == 0;
        s.layer.displaySyncEnabled = s.settings.vsync;
        return true;
    }
    void shutdown() override
    {
        auto& s = state();
        std::lock_guard lock(s.mutex);
        if (s.queue)
            flush(true);
        clear_bindings();
        for (GpuSurface** surface : {&s.target, &s.depth, &s.back, &s.default_depth}) {
            release(*surface);
            *surface = nullptr;
        }
        s.ready = s.made = false;
        s.depths.clear();
        s.samplers.clear();
        s.pipelines.clear();
        s.visibility = nil;
        s.white = nil;
        s.gamma = nil;
        s.library = nil;
        s.queue = nil;
        s.layer.device = nil;
        s.device = nil;
    }
};
} // namespace

void clear_bindings() { copy_bindings(state().bound, {}); }

GpuContext& context()
{
    static MetalContext context;
    return context;
}

long MetalGpu::get_render_state(GpuRenderState st, uint32_t* value)
{
    *value = state_block().render_state(st);
    return kResultOk;
}
long MetalGpu::get_stage_state(uint32_t stage, GpuStageState st, uint32_t* value)
{
    *value = state_block().stage_state(stage, st);
    return kResultOk;
}
long MetalGpu::get_sampler_state(uint32_t sampler, GpuSamplerState st, uint32_t* value)
{
    *value = state_block().sampler_state(sampler, st);
    return kResultOk;
}
long MetalGpu::get_transform(GpuTransform t, float* value)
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
long MetalGpu::get_viewport(GpuViewport* out)
{
    *out = state_block().viewport;
    auto* target = state().target;
    if (out->width == 0 && target) {
        const auto size = size_at(*target->image, target->level);
        *out = {.width = size.width, .height = size.height, .max_z = 1};
    }
    return kResultOk;
}
long MetalGpu::get_vertex_format(uint32_t* fvf)
{
    *fvf = state_block().vertex_format;
    return kResultOk;
}
long MetalGpu::get_vertex_shader(GpuVertexShader** out)
{
    *out = state_block().vertex_shader;
    return kResultOk;
}
long MetalGpu::get_pixel_shader(GpuPixelShader** out)
{
    std::lock_guard lock(state().mutex);
    *out = retain(state().bound.pixel);
    return kResultOk;
}
long MetalGpu::create_pixel_shader(const char* source, uint32_t bytes, GpuPixelShader** out)
{
    *out = nullptr;
    auto program = classify_pixel_shader({source, bytes});
    if (!program.known)
        return kResultInvalidCall;
    *out = new GpuPixelShader{{}, program};
    return kResultOk;
}
uint32_t MetalGpu::release_pixel_shader(GpuPixelShader* shader)
{
    std::lock_guard lock(state().mutex);
    return release(shader);
}
long MetalGpu::send_texture(uint32_t n, GpuTexture* texture)
{
    if (n >= kGpuSamplerCount)
        return kResultInvalidCall;
    std::lock_guard lock(state().mutex);
    bind(state().bound.textures[n], texture);
    return kResultOk;
}
long MetalGpu::send_pixel_shader(GpuPixelShader* shader)
{
    std::lock_guard lock(state().mutex);
    bind(state().bound.pixel, shader);
    return kResultOk;
}
long MetalGpu::send_save_state(void** out)
{
    std::lock_guard lock(state().mutex);
    auto* saved = new Bindings;
    copy_bindings(*saved, state().bound);
    *out = saved;
    return kResultOk;
}
long MetalGpu::send_restore_state(void* saved)
{
    std::lock_guard lock(state().mutex);
    copy_bindings(state().bound, *static_cast<Bindings*>(saved));
    return kResultOk;
}
uint32_t MetalGpu::send_release_saved_state(void* ptr)
{
    std::lock_guard lock(state().mutex);
    auto* saved = static_cast<Bindings*>(ptr);
    copy_bindings(*saved, {});
    delete saved;
    return 0;
}
// Gpu already recorded these values. The native pipeline reads them at draw time.
long MetalGpu::send_render_state(GpuRenderState, uint32_t) { return kResultOk; }
long MetalGpu::send_stage_state(uint32_t, GpuStageState, uint32_t) { return kResultOk; }
long MetalGpu::send_sampler_state(uint32_t, GpuSamplerState, uint32_t) { return kResultOk; }
long MetalGpu::send_vertex_format(uint32_t) { return kResultOk; }
long MetalGpu::send_pixel_constants(uint32_t, const float*, uint32_t) { return kResultOk; }
long MetalGpu::send_vertex_shader(GpuVertexShader*) { return kResultOk; }
long MetalGpu::send_vertex_constants(uint32_t, const float*, uint32_t) { return kResultOk; }
long MetalGpu::send_material(const GpuMaterial&) { return kResultOk; }
long MetalGpu::send_light(uint32_t, const GpuLight&) { return kResultOk; }
long MetalGpu::send_light_enabled(uint32_t, bool) { return kResultOk; }
long MetalGpu::send_transform(GpuTransform, const float*) { return kResultOk; }
long MetalGpu::send_viewport(const GpuViewport&) { return kResultOk; }
long MetalGpu::test_cooperative_level() { return state().made ? kResultOk : kResultDeviceLost; }
} // namespace render::metal
