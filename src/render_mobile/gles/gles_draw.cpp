#ifdef IPAD_LAYER_CPU_COMPARE
#include "render_mobile/gles/layer_cpu_probe.h"
#endif
#include "render_mobile/gles/retina_probe.h"
#include "render_mobile/gles/world_probe.h"
#include "install.h"
#include "control_overlay.h"
#include "hud.h"
#include "effects.h"
#ifdef IPAD_SIZE_PROBE
#include "render_mobile/size_probe.h"
#endif
#include "trails.h"
#include "particles.h"
#include "layers.h"
#include "compiled_material.h"
#ifdef IPAD_POSITION_PROBE
#include "render_mobile/position16.h"
#endif
#ifdef IPAD_JUMP_TRACE
#include "jump_trace.h"
#include <set>
#endif
#include "render_mobile/world.h"
#ifdef IPAD_FACADES
#include "platform/walk_profile.h"
#include "platform/walk_cache.h"
#include "raster_test.h"
#include "platform/boxes.h"
#endif
#include "world_backend.h"
#include "render_mobile/mobile_range.h"
#include "render_mobile/mobile_particles.h"
#include "triangle_batch.h"
#include "gles_gpu.h"
#include "gles_state.h"
#include "mip_probe.h"
#ifdef IPAD_MIP_COMPARE
#include <OpenGLES/ES2/glext.h>
#endif
#include "engine/gfx/rt_vertex_attributes.h"
#include "engine/gfx/ui_backend.h"
#include "engine/gfx/texel_decode.h"
#include "gpu_metal/metal_formats.h"
#include "platform/sdl_window.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <string>

#include "wait_trace.h"
#include "state_commands.h"
#include "stream_probe.h"
#include "dynamic_stream.h"
#include "batch_probe.h"
#include "texture_probe.h"
#ifdef IPAD_PVRTC
#include "pvrtc_probe.h"
#endif
#ifdef IPAD_DXT_NEON
#include "render_mobile/dxt_neon.h"
#endif

#ifdef IPAD_FACADES
#include <unordered_map>
#endif
namespace render::gles {
using namespace gpu_value;
UiBackend& ui_backend();
bool allocate_targets();

namespace {
TriangleBatch batch{};
unsigned issued, skipped;
void flush_batch()
{
    if (!batch.count)
        return;
    glDrawArrays(GL_TRIANGLES, 0, batch.count);
    ++issued;
    batch.count = 0;
}

// A pending batch uses the current GL state. Finish it before changing
// any binding, uniform or fixed-function state that would affect its pixels.
template <class T>
struct Cached {
    T value{};
    bool valid{};
    bool change(const T& next, unsigned calls = 1)
    {
        if (valid && value == next) {
            skipped += calls;
            return false;
        }
        flush_batch();
        valid = true;
        value = next;
        return true;
    }
};
struct Layout {
    uintptr_t address;
    unsigned stride, format, buffer;
    bool textured;
    bool operator==(const Layout&) const = default;
};
struct DrawState {
    Cached<Image*> target, texture;
    Cached<GLuint> program, array, element;
    Cached<Layout> layout;
    Cached<std::array<unsigned, 4>> viewport;
    Cached<std::array<unsigned, 2>> wrap;
    Cached<unsigned> cull, depthFunc, depthWrite, depthTest, blendEnabled;
    Cached<std::array<unsigned, 2>> blendFactors;
    struct Parameters {
        Cached<std::array<unsigned, 4>> viewport;
        Cached<unsigned> screen, offscreen, textured, program, colourOp, alphaOp, unlit, textureAlpha;
        Cached<float> cutoff, fixedAlpha;
        Cached<std::array<float, 4>> factor;
        Cached<GpuMatrix> matrices[3];
    } parameters[programCount];
} cache;
// Only the generic draw path populates this cache. Native passes can
// invalidate it repeatedly without an intervening generic draw.
bool cacheUsed{};
} // namespace
void invalidate_draw_state()
{
    flush_batch();
#ifdef IPAD_LAYER_CPU_COMPARE
    ++layer_cpu::counts.invalidations;
    layer_cpu::counts.bytes = sizeof(cache);
    if (layer_cpu::enabled && !cacheUsed) {
        ++layer_cpu::counts.skipped;
        return;
    }
#else
    if (!cacheUsed) return;
#endif
    cache = {};
    cacheUsed = false;
}

Buffer::~Buffer()
{
    if (name)
        invalidate_draw_state();
    if (name)
        glstate::deleteBuffers(1, &name);
}

Image::~Image()
{
#ifdef IPAD_RASTER_TEST
    if (rasterCopy) glstate::deleteTextures(1,&rasterCopy);
#endif
    if (texture || framebuffer)
        invalidate_draw_state();
    if (framebuffer)
        glstate::deleteFramebuffers(1, &framebuffer);
    if (depthTexture) glstate::deleteTextures(1, &depthTexture);
    if (depth)
        glDeleteRenderbuffers(1, &depth);
    if (texture)
        glstate::deleteTextures(1, &texture);
}

#ifdef IPAD_MIP_COMPARE
static void prepare_mips(Image& img)
{
    const auto& d = img.desc;
    if (!img.opaque || (d.usage & (kUsageDynamic | kUsageRenderTarget)) ||
        img.levels.size() < 2 || std::max(d.width, d.height) < 128 ||
        (d.width & (d.width - 1)) || (d.height & (d.height - 1)))
        return;
    const auto layout = metal::format_layout(d.format);
    if (layout.block_side != 4) return;
    static const bool limited = [] {
        const bool available = SDL_GL_ExtensionSupported("GL_APPLE_texture_max_level");
        SDL_Log("mip max_level=%d", int(available));
        return available;
    }();
    unsigned w = d.width, h = d.height, extra = 0;
    texel::Image rgba;
    for (unsigned i = 1; i < img.levels.size(); ++i) {
        w = std::max(1u, w/2);
        h = std::max(1u, h/2);
        if (img.levels[i].locked || img.levels[i].gpu_modified) return;
        const auto& bytes = img.levels[i].bytes;
        const auto pitch = metal::blocks(w, layout) * layout.source_bytes;
        if (bytes.size() != pitch * metal::blocks(h, layout) ||
            !texel::decode(d.format, w, h, bytes, pitch, &rgba) ||
            !std::all_of(rgba.texels.begin(), rgba.texels.end(), [](const auto& p){return p[3]==255;}))
            return;
        glTexImage2D(GL_TEXTURE_2D, i, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.texels.data());
        extra += w*h*4;
    }
    if (limited)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL_APPLE, img.levels.size() - 1);
    else if (w != 1 || h != 1) {
        // Diagnostic fallback for drivers requiring a complete pyramid.
        glGenerateMipmap(GL_TEXTURE_2D);
        while (w > 1 || h > 1) {
            w = std::max(1u, w/2);
            h = std::max(1u, h/2);
            extra += w*h*4;
        }
    }
    if (auto error = glGetError()) {
        ++mip_probe::errors;
        SDL_Log("mip GL error=%x", error);
        return;
    }
    img.mipReady = true;
    ++mip_probe::images;
    mip_probe::bytes += extra;
}
#endif

#ifdef IPAD_RETINA_RGB565
static unsigned packedUploads{}, packedErrors{};
static uint64_t packedPixels{}, worldPixels{}, packingNS{};
#endif

#ifdef IPAD_FACADES
#include "half_image.inl"
#endif
void upload(Image& img, [[maybe_unused]] bool world)
{
#ifdef IPAD_NOOP_COMPARE
    if (noop::active && (img.dirty || !img.texture)) {
        ++noop::cold;
        return; // Leave the image dirty until the next real frame.
    }
#endif
    if (!img.texture) {
        glGenTextures(1, &img.texture);
        img.dirty = true;
    }
    glstate::bindTexture(GL_TEXTURE_2D, img.texture);
#ifdef IPAD_MIP_COMPARE
    if (img.dirty) {
        img.mipReady = img.mipActive = false;
    } else if (img.mipReady) {
        const bool active = world && mip_probe::enabled;
        if (active != img.mipActive) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, active ? GL_LINEAR_MIPMAP_NEAREST : GL_LINEAR);
            img.mipActive = active;
        }
        mip_probe::filtered += active;
    }
#endif
    if (!img.dirty)
        return;
    WORLD_DETAIL(upload);
    auto& d = img.desc;
    const auto layout = metal::format_layout(d.format);
    auto& bytes = img.levels[0].bytes;
#ifdef IPAD_PVRTC
    if (world && !bytes.empty()) {
        pvrtc::worldPixels += d.width*d.height;
        if (d.width==d.height && layout.block_side==4 && !img.framebuffer &&
            !(d.usage & (kUsageDynamic | kUsageRenderTarget)) && pvrtc::upload(d.width,d.format,bytes)) {
            img.opaque = true;
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            img.set_wrap(GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
            img.dirty = false;
            return;
        }
    }
#endif
    texel::Image rgba;
#ifdef IPAD_TEXTURE_TRACE
    const auto start = SDL_GetTicksNS();
#endif
    [[maybe_unused]] bool accelerated = false;
    if (!bytes.empty()) {
        const auto pitch = metal::blocks(d.width, layout) * layout.source_bytes;
#ifdef IPAD_DXT_NEON
        accelerated = mobile::dxt::decode(d.format, d.width, d.height, bytes, pitch, rgba);
        if (!accelerated)
#endif
            texel::decode(d.format, d.width, d.height, bytes, pitch, &rgba);
    }
#ifdef IPAD_TEXTURE_TRACE
    const auto decoded = SDL_GetTicksNS();
#endif
    img.opaque = !rgba.empty() && std::all_of(rgba.texels.begin(), rgba.texels.end(),
        [](const auto& pixel){ return pixel[3]==255; });
#ifdef IPAD_TEXTURE_TRACE
    const auto checked = SDL_GetTicksNS();
#endif
#ifdef IPAD_RETINA_RGB565
    if (world) worldPixels += rgba.texels.size();
    // Even width keeps every row aligned to the default four-byte unpack boundary.
    if (world && img.opaque && !img.framebuffer && layout.block_side == 4 && !(d.width & 1) &&
        !(d.usage & (kUsageDynamic | kUsageRenderTarget))) {
        const auto started = SDL_GetTicksNS();
        std::vector<uint16_t> packed(rgba.texels.size());
        for (size_t i = 0; i < packed.size(); ++i) {
            const auto& p = rgba.texels[i];
            packed[i] = uint16_t(((p[0] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[2] >> 3));
        }
        packingNS += SDL_GetTicksNS() - started;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, d.width, d.height, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, packed.data());
        if (const auto error = glGetError()) {
            ++packedErrors;
            SDL_Log("rgb565 GL error=%x", error);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, d.width, d.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.texels.data());
        } else {
            ++packedUploads;
            packedPixels += packed.size();
        }
    } else
#endif
    {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, d.width, d.height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     rgba.empty() ? nullptr : rgba.texels.data());
    }
#ifdef IPAD_TEXTURE_TRACE
    if (!texture_probe::done && !bytes.empty())
        texture_probe::events.push_back({trace::tick, d.format, d.width, d.height, accelerated,
                                        texture_probe::preloading, decoded-start, checked-decoded,
                                        SDL_GetTicksNS()-checked});
#endif
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
#ifdef IPAD_MIP_COMPARE
    if (!img.framebuffer) prepare_mips(img);
    if (world && mip_probe::enabled && img.mipReady) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_NEAREST);
        img.mipActive = true;
        ++mip_probe::filtered;
    }
#endif
    img.set_wrap(GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
    img.dirty = false;
}

GLuint compile_shader(GLenum type, const char* source)
{
    GLuint id = glCreateShader(type);
    glShaderSource(id, 1, &source, nullptr);
    glCompileShader(id);
    GLint ok = 0;
    glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char msg[512]{};
        glGetShaderInfoLog(id, sizeof msg, nullptr, msg);
        SDL_Log("GLES: %s", msg);
        glDeleteShader(id);
        return 0;
    }
    return id;
}
namespace {
struct Uniforms {
    GLint offsets, weights, axis;
    GLint viewport;
    GLint screen;
    GLint offscreen;
    GLint world;
    GLint view;
    GLint projection;
    GLint textured;
    GLint program;
    GLint colourOp;
    GLint alphaOp;
    GLint factor;
    GLint fixedAlpha;
    GLint unlit;
    GLint textureAlpha;
    GLint cutoff;
} locations[programCount];

constexpr unsigned hudSlot = 2, effectSlot = 3, blurSlot = 4, trailSlot = 5;
constexpr unsigned textureHudSlot = 6, maskHudSlot = 7, solidHudSlot = 8, controlsSlot = 9;
static_assert(controlsSlot+1 == programCount);

bool fast_hud()
{
#ifdef IPAD_HUD_COMPARE
    return hud_probe::enabled;
#else
    return true;
#endif
}

bool link_program(unsigned slot, GLuint vs, GLuint fs)
{
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return false;
    }
    auto& p = state().programs[slot];
    auto& uniforms = locations[slot];
    p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glBindAttribLocation(p, 0, "position");
    glBindAttribLocation(p, 1, "colour");
    glBindAttribLocation(p, 2, "uv");
    glLinkProgram(p);
    if (slot == blurSlot) {
        uniforms.offsets = glGetUniformLocation(p, "offsets");
        uniforms.weights = glGetUniformLocation(p, "weights");
        uniforms.axis = glGetUniformLocation(p, "axis");
    }
    uniforms.viewport = glGetUniformLocation(p, "viewport");
    uniforms.screen = glGetUniformLocation(p, "screen");
    uniforms.offscreen = glGetUniformLocation(p, "offscreen");
    uniforms.world = glGetUniformLocation(p, "world");
    uniforms.view = glGetUniformLocation(p, "view");
    uniforms.projection = glGetUniformLocation(p, "projection");
    uniforms.textured = glGetUniformLocation(p, "textured");
    uniforms.program = glGetUniformLocation(p, "program");
    uniforms.colourOp = glGetUniformLocation(p, "colourOp");
    uniforms.alphaOp = glGetUniformLocation(p, "alphaOp");
    uniforms.factor = glGetUniformLocation(p, "factor");
    uniforms.fixedAlpha = glGetUniformLocation(p, "fixedAlpha");
    uniforms.unlit = glGetUniformLocation(p, "unlit");
    uniforms.textureAlpha = glGetUniformLocation(p, "textureAlpha");
    uniforms.cutoff = glGetUniformLocation(p, "cutoff");

    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        glstate::deleteProgram(p);
        p = 0;
    }
    return ok;
}

bool make_program(bool alphaTest)
{
    auto vs = compile_shader(GL_VERTEX_SHADER, R"(
        attribute vec4 position, colour;
        attribute vec2 uv;
        uniform mat4 world, view, projection;
        uniform vec4 viewport;
        uniform bool screen, offscreen;
        varying lowp vec4 diffuse;
        varying mediump vec2 coord;
        void main(){
            vec4 p;
            if(screen){
                vec2 xy=(position.xy-viewport.xy+0.5)/viewport.zw;
                p=vec4(2.0*xy.x-1.0,1.0-2.0*xy.y,position.z,1.0);
            }else p=projection*view*world*vec4(position.xyz,1.0);
            if(offscreen) p.y=-p.y;
            p.z=2.0*p.z-p.w;
            gl_Position=p;
            diffuse=colour.bgra;
            coord=uv;
        })");
    // A shader containing discard prevents the SGX from rejecting hidden
    // opaque fragments early, even when the cutoff is zero.
    std::string fragment = alphaTest ? "#define ALPHA_TEST\n" : "";
    fragment += R"(
        precision mediump float;
        varying lowp vec4 diffuse;
        varying mediump vec2 coord;
        uniform sampler2D image;
        uniform bool textured;
        uniform float cutoff;
        uniform int program, colourOp, alphaOp;
        uniform vec4 factor;
        uniform float fixedAlpha;
        uniform bool unlit, textureAlpha;
        void main(){
            vec4 t=textured?texture2D(image,coord):vec4(1.0);
            vec4 v=unlit?vec4(vec3(0.5),diffuse.a):diffuse;
            vec4 c=v*t;
            if(program==0) {
                if(colourOp==1) c.rgb=v.rgb;
                if(colourOp==2) c.rgb=t.rgb;
                if(colourOp==5) c.rgb*=2.0;
                if(colourOp==6) c.rgb*=4.0;
                if(alphaOp==1) c.a=v.a;
                if(alphaOp==2) c.a=t.a;
                if(alphaOp==5) c.a*=2.0;
            }else if(program==2) c=vec4(2.0*v.rgb*factor.rgb,v.a);
            else if(program==3) c=dot(t.rgb-factor.rgb,vec3(1.0))+factor.a>0.5?t:vec4(0.0);
            else if(program==4) c=vec4(2.0*v.a*t.a);
            else if(program==5) c=vec4(2.0*fixedAlpha*t.a);
            else {
                c.rgb*=4.0*factor.rgb;
                c.a=program==6?2.0*fixedAlpha*t.a:(textureAlpha?t.a:2.0*v.a*t.a);
            }
#ifdef ALPHA_TEST
            if(c.a<cutoff) discard;
#endif
            gl_FragColor=c;
        })";
    auto fs = compile_shader(GL_FRAGMENT_SHADER, fragment.c_str());
    return link_program(alphaTest, vs, fs);
}

class Context final : public GpuContext {
public:
    bool create_instance() override { return SDL_GL_GetCurrentContext() != nullptr; }
    bool adapter_ready() override { return create_instance(); }
    uint32_t sample_quality_levels(const GpuSampleQuery&) override { return 0; }
    void configure(const GpuSettings& settings) override { state().settings = settings; }
    long create_device(const GpuDeviceRequest& req) override
    {
        auto& s = state();
        s.settings.width = req.width;
        s.settings.height = req.height;
        s.settings.samples = s.settings.sample_quality = 0;
        s.made = (mobile::native_only() || (make_program(false) && make_program(true))) && allocate_targets();
        if (mobile::native_only())
            SDL_Log("native-only: compatibility shaders disabled");
        if (s.made && !link_program(hudSlot, compile_shader(GL_VERTEX_SHADER, hudVertex),
                                    compile_shader(GL_FRAGMENT_SHADER, hudFragment)))
            SDL_Log("Mobile HUD shader unavailable");
        if (s.made && s.programs[hudSlot]) {
            auto optional = [](unsigned slot, const char* vs, const char* fs) {
                if (!link_program(slot, compile_shader(GL_VERTEX_SHADER, vs), compile_shader(GL_FRAGMENT_SHADER, fs)))
                    SDL_Log("HUD variant %u unavailable, using general shader", slot);
            };
            optional(textureHudSlot, hudVertex, hudTextureFragment);
            optional(maskHudSlot, hudVertex, hudMaskFragment);
            optional(solidHudSlot, hudVertex, hudSolidFragment);
            optional(controlsSlot, controlsVertex, controlsFragment);
        }
        if (s.made && !link_program(effectSlot, compile_shader(GL_VERTEX_SHADER, hudVertex),
                                    compile_shader(GL_FRAGMENT_SHADER, effectFragment)))
            SDL_Log("Mobile effect shader unavailable");
        if (s.made && !link_program(blurSlot, compile_shader(GL_VERTEX_SHADER, hudVertex),
                                    compile_shader(GL_FRAGMENT_SHADER, blurFragment)))
            SDL_Log("Mobile blur shader unavailable");
        if (s.made && !link_program(trailSlot, compile_shader(GL_VERTEX_SHADER, trailVertex),
                                    compile_shader(GL_FRAGMENT_SHADER, trailFragment)))
            SDL_Log("Mobile trail shader unavailable");
        SDL_Log("GLES device %ux%u ready=%d", req.width, req.height, s.made);
        return s.made ? kResultOk : kResultFail;
    }
    GpuSettings settings() const override { return state().settings; }
    const GpuAdapterInfo& adapter() const override { return state().adapter; }
    bool depth_textures_supported() override { return false; }
    GpuCaps caps() override { return {.pixel_shaders_1_1 = true, .stream_offset = true, .max_anisotropy = 1}; }
    bool device_made() const override { return state().made; }
    void mark_ready() override { state().ready = state().made; }
    bool ready() const override { return state().ready; }
    bool reset() override
    {
        finish_target();
        mobile::reset();
        gpu().reset_state_block();
        return allocate_targets();
    }
    void set_back_buffer_size(const GpuBackBufferSize& size) override
    {
        state().settings.width = size.width;
        state().settings.height = size.height;
    }
    void set_multisample(uint32_t, uint32_t) override {}
    void set_windowed(bool on) override { state().settings.windowed = on; }
    void shutdown() override
    {
        auto& s = state();
        finish_target();
        restore_drawable_depth();
        mobile::reset();
        mobile::shutdown_world();
        mobile::reset_layers();
        particles::shutdown();
        glstate::deleteTextures(2, s.controlTextures);
        for (auto& texture : s.controlTextures) texture = 0;
        for (auto& version : s.controlVersions) version = 0;
        for (auto& program : s.programs) {
            if (program) glstate::deleteProgram(program);
            program = 0;
        }
        s.made = s.ready = false;
    }
};
GLenum blend(uint32_t value)
{
    constexpr GLenum modes[] = {GL_ONE,
                                GL_ZERO,
                                GL_ONE,
                                GL_SRC_COLOR,
                                GL_ONE_MINUS_SRC_COLOR,
                                GL_SRC_ALPHA,
                                GL_ONE_MINUS_SRC_ALPHA,
                                GL_DST_ALPHA,
                                GL_ONE_MINUS_DST_ALPHA,
                                GL_DST_COLOR,
                                GL_ONE_MINUS_DST_COLOR,
                                GL_SRC_ALPHA_SATURATE};
    return value < std::size(modes) ? modes[value] : GL_ONE;
}
uint32_t elements(GpuPrimitive p, uint32_t n)
{
    switch (p) {
    case GpuPrimitive::kPointList:
        return n;
    case GpuPrimitive::kLineList:
        return n * 2;
    case GpuPrimitive::kLineStrip:
        return n + 1;
    case GpuPrimitive::kTriangleList:
        return n * 3;
    default:
        return n + 2;
    }
}
unsigned draws;
static Uint64 firstDraw;
// Retain static meshes on the GPU. Skinned and immediate data stay in
// client memory so rewriting a dynamic stream never stalls on a prior draw.
bool bind_static(GLenum target, Buffer* buffer)
{
    auto& binding = target == GL_ARRAY_BUFFER ? cache.array : cache.element;
    if (!buffer || buffer->dynamic) {
        if (binding.change(0))
            glstate::bindBuffer(target, 0);
        return false;
    }
#ifdef IPAD_NOOP_COMPARE
    // A real upload would target the last live binding. Keep the CPU copy
    // dirty until submission resumes.
    if (noop::active && (!buffer->name || buffer->dirty)) {
        ++noop::cold;
        return false;
    }
#endif
    if (!buffer->name)
        glGenBuffers(1, &buffer->name);
    if (binding.change(buffer->name))
        glstate::bindBuffer(target, buffer->name);
    if (buffer->dirty) {
        glBufferData(target, buffer->data.size(), buffer->data.data(), GL_STATIC_DRAW);
        buffer->dirty = false;
    }
    return true;
}

template <unsigned PassSlot = 0>
long submit(GpuPrimitive p, uint32_t n, const uint8_t* v, uint32_t stride, const void* indices = nullptr,
            Buffer* vb = nullptr, Buffer* ib = nullptr, unsigned first = 0, unsigned vertices = 0, GpuTexture* source = nullptr,
            Effect effect = Effect::Copy, const BlurKernel* kernel = nullptr)
{
    if (!v || !stride || !n)
        return kResultInvalidCall;
    if (!draws && !mobile::stats.accepted && !mobile::stats.direct)
        firstDraw = SDL_GetTicksNS();
    auto& s = state();
    const auto& b = gpu().state_block();
    using R = GpuRenderState;
    auto rs = [&](R r) { return b.render_state(r); };
#ifdef IPAD_NATIVE_ONLY
    if constexpr (!PassSlot) {
        ++mobile::stats.blocked;
        static std::set<std::array<unsigned, 6>> seen;
        const unsigned shader = s.bound.pixel ? unsigned(s.bound.pixel->program.program) : 255;
        if (seen.size() < 64 && seen.insert({b.vertex_format, stride, unsigned(p), shader, !!indices, !!trace::tick}).second)
            SDL_Log("native-only: blocked tick=%u fvf=%x stride=%u shape=%u n=%u indexed=%d shader=%d tex=%d blend=%u/%u writes=%u/%u",
                    trace::tick, b.vertex_format, stride, unsigned(p), n, !!indices,
                    s.bound.pixel ? int(s.bound.pixel->program.program) : -1, !!s.bound.textures[0],
                    rs(R::kSrcBlend), rs(R::kDestBlend), rs(R::kColourWriteEnable), rs(R::kZWriteEnable));
        return kResultOk;
    }
#endif
    constexpr bool screenPass = PassSlot && PassSlot != trailSlot;
    const auto format = PassSlot == trailSlot && stride == 36 ? (kFvfXyz | kFvfNormal | kFvfDiffuse | kFvfTex1) :
                        PassSlot == effectSlot && effect == Effect::Picture ? (kFvfXyzRhw | kFvfTex1) :
                        PassSlot == trailSlot ? (kFvfXyz | kFvfDiffuse | (stride == 24 ? kFvfTex1 : 0)) :
                        screenPass ? (kFvfXyzRhw | kFvfDiffuse | kFvfTex1) : b.vertex_format;
    const auto attr = rt::vertex_attributes(format);
    const bool screen = (format & 14) == kFvfXyzRhw;
    if (stride < (screen ? 16 : 12))
        return kResultInvalidCall;
    particles::finish();
    cacheUsed = true;
    if (cache.target.change(s.target->image.get())) {
        use_target();
        cache.texture.valid = false;
    }
    const bool alphaTest = rs(R::kAlphaTestEnable) && (rs(R::kAlphaRef) & 255);
    unsigned slot = PassSlot ? PassSlot : unsigned(alphaTest);
    if constexpr (PassSlot == hudSlot) {
        const bool hasImage = source && attr.uv <= stride - 8;
        if (fast_hud()) {
            unsigned next = hudSlot;
            if (!alphaTest) next = hasImage ? textureHudSlot : solidHudSlot;
            // Transparent black preserves the destination only for these
            // blends, and only if a rejected pixel has no other side effects.
            else if (hasImage && rs(R::kAlphaBlendEnable) &&
                     (!rs(R::kZEnable) || !rs(R::kZWriteEnable)) && !rs(R::kStencilEnable) &&
                     rs(R::kBlendOp)==kBlendOpAdd &&
                     (rs(R::kSrcBlend)==kBlendSrcAlpha || rs(R::kSrcBlend)==kBlendOne) &&
                     (rs(R::kDestBlend)==kBlendInvSrcAlpha || rs(R::kDestBlend)==kBlendOne))
                next = maskHudSlot;
            if (s.programs[next]) slot = next;
        }
#ifdef IPAD_HUD_COMPARE
        auto& c=hud_probe::counts;
        if (slot==textureHudSlot) ++c.textured;
        else if (slot==maskHudSlot) ++c.masked;
        else if (slot==solidHudSlot) ++c.solid;
        else ++c.generic;
#endif
    }
    const auto& uniforms = locations[slot];
    auto& params = cache.parameters[slot];
    if (cache.program.change(s.programs[slot]))
        glstate::useProgram(s.programs[slot]);
    GpuViewport vp = b.viewport;
    if (!vp.width)
        gpu().get_viewport(&vp);
    const auto scale = s.target->image->scaleEighths;
    const bool offscreen = s.target != s.back;
    auto y = offscreen ? vp.y : s.target->image->desc.height - vp.y - vp.height;
    const std::array<unsigned, 4> rect = {scaled(vp.x, scale), scaled(y, scale),
                                          scaled(vp.x + vp.width, scale) - scaled(vp.x, scale),
                                          scaled(y + vp.height, scale) - scaled(y, scale)};
    if (cache.viewport.change(rect))
        glstate::viewport(rect[0], rect[1], rect[2], rect[3]);
    if (params.viewport.change({vp.x, vp.y, vp.width, vp.height}))
        glUniform4f(uniforms.viewport, vp.x, vp.y, vp.width, vp.height);
    if (!PassSlot && params.screen.change(screen))
        glUniform1i(uniforms.screen, screen);
    if (params.offscreen.change(offscreen))
        glUniform1i(uniforms.offscreen, offscreen);
    if (!screen) {
        const GLint slots[] = {uniforms.world, uniforms.view, uniforms.projection};
        for (unsigned i = 0; i < 3; i++)
            if (params.matrices[i].change(b.transforms[i]))
                glUniformMatrix4fv(slots[i], 1, GL_FALSE, b.transforms[i].data());
    }
    auto* tex = screenPass ? source : s.bound.textures[0];
    const bool textured = tex && attr.uv <= stride - 8;
    if (uniforms.textured>=0 && params.textured.change(textured))
        glUniform1i(uniforms.textured, textured);
    if (textured) {
        auto& img = *tex->image;
        if (img.dirty)
            cache.texture.valid = false;
        if (cache.texture.change(&img, 2)) {
            glstate::activeTexture(GL_TEXTURE0);
            upload(img);
            cache.wrap.valid = false;
        }
        const auto& d = img.desc;
        if (!(d.width & (d.width - 1)) && !(d.height & (d.height - 1))) {
            unsigned u = b.sampler_state(0, GpuSamplerState::kAddressU),
                     vMode = b.sampler_state(0, GpuSamplerState::kAddressV);
            if (cache.wrap.change({u, vMode}, 2)) {
                img.set_wrap(u == 1 ? GL_REPEAT : GL_CLAMP_TO_EDGE, vMode == 1 ? GL_REPEAT : GL_CLAMP_TO_EDGE);
            }
        }
    }
    if constexpr (PassSlot == blurSlot) {
        flush_batch();
        glUniform4fv(uniforms.offsets, 1, kernel->offsets.data());
        glUniform4fv(uniforms.weights, 1, kernel->weights.data());
        glUniform2f(uniforms.axis, kernel->horizontal ? 1.f : 0.f, kernel->horizontal ? 0.f : 1.f);
    } else if constexpr (PassSlot == effectSlot) {
        if (params.program.change(unsigned(effect)))
            glUniform1i(uniforms.program, int(effect));
        if (effect == Effect::Cutoff && params.factor.change(b.pixel_constants[0]))
            glUniform4fv(uniforms.factor, 1, b.pixel_constants[0].data());
    } else if constexpr (!screenPass) {
        const auto shader = s.bound.pixel ? s.bound.pixel->program : ShaderProgram{};
        auto uniformInt = [](Cached<unsigned>& slot, GLint location, unsigned value) {
            if (slot.change(value))
                glUniform1i(location, value);
        };
        uniformInt(params.program, uniforms.program, unsigned(shader.program));
        uniformInt(params.colourOp, uniforms.colourOp, b.stage_state(0, GpuStageState::kColourOp));
        uniformInt(params.alphaOp, uniforms.alphaOp, b.stage_state(0, GpuStageState::kAlphaOp));
        if (params.factor.change(b.pixel_constants[0]))
            glUniform4fv(uniforms.factor, 1, b.pixel_constants[0].data());
        if (params.fixedAlpha.change(b.pixel_constants[4][3]))
            glUniform1f(uniforms.fixedAlpha, b.pixel_constants[4][3]);
        uniformInt(params.unlit, uniforms.unlit, shader.unlit);
        uniformInt(params.textureAlpha, uniforms.textureAlpha, shader.material_alpha_flags & 1);
    }
    float cutoff = alphaTest ? (rs(R::kAlphaRef) & 255) / 255.f : 0;
    if (uniforms.cutoff>=0 && params.cutoff.change(cutoff))
        glUniform1f(uniforms.cutoff, cutoff);
    const unsigned cull = screenPass ? kCullNone : rs(R::kCullMode);
    if (cache.cull.change(cull * 2 + offscreen)) {
        if (cull == kCullClockwise || cull == kCullCounterClockwise) {
            glstate::capability(GL_CULL_FACE, true);
            glstate::frontFace(offscreen ? GL_CCW : GL_CW);
            glstate::cullFace(cull == kCullClockwise ? GL_FRONT : GL_BACK);
        } else
            glstate::capability(GL_CULL_FACE, false);
    }
    if (cache.depthTest.change(rs(R::kZEnable))) {
        if (rs(R::kZEnable))
            glstate::capability(GL_DEPTH_TEST, true);
        else
            glstate::capability(GL_DEPTH_TEST, false);
    }
    if (cache.depthWrite.change(rs(R::kZWriteEnable)))
        glstate::depthMask(rs(R::kZWriteEnable) != 0);
    if (cache.depthFunc.change(rs(R::kZFunc)))
        glstate::depthFunc(GL_NEVER + std::clamp(rs(R::kZFunc), 1u, 8u) - 1);
    if (cache.blendEnabled.change(rs(R::kAlphaBlendEnable))) {
        if (rs(R::kAlphaBlendEnable))
            glstate::capability(GL_BLEND, true);
        else
            glstate::capability(GL_BLEND, false);
    }
    if (rs(R::kAlphaBlendEnable) && cache.blendFactors.change({rs(R::kSrcBlend), rs(R::kDestBlend)}))
        glstate::blendFunc(blend(rs(R::kSrcBlend)), blend(rs(R::kDestBlend)));
    auto layout = [&](uintptr_t address) {
        if (!cache.layout.change({address, stride, format, cache.array.value, textured}, 6))
            return;
        glstate::attribute(0, true);
        glVertexAttribPointer(0, screen ? 4 : 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(address));
        if (attr.colour <= stride - 4) {
            glstate::attribute(1, true);
            glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride,
                                  reinterpret_cast<const void*>(address + attr.colour));
        } else {
            glstate::attribute(1, false);
            glVertexAttrib4f(1, 1, 1, 1, 1);
        }
        if (textured) {
            glstate::attribute(2, true);
            glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(address + attr.uv));
        } else
            glstate::attribute(2, false);
    };
    const bool indexed = indices != nullptr;
    using Shape = TriangleBatch::Shape;
    if (n <= 32 && stride <= 64 &&
        (p == GpuPrimitive::kTriangleList || p == GpuPrimitive::kTriangleStrip || p == GpuPrimitive::kTriangleFan)) {
        bind_static(GL_ARRAY_BUFFER, nullptr);
        layout(reinterpret_cast<uintptr_t>(batch.bytes.data()));
        auto shape = p == GpuPrimitive::kTriangleList    ? Shape::list
                     : p == GpuPrimitive::kTriangleStrip ? Shape::strip
                                                         : Shape::fan;
        if (batch.append(shape, n, v, stride, indices, first, indexed ? vertices : elements(p, n))) {
            ++draws;
            return kResultOk;
        }
    }
    flush_batch();
    const auto address =
        bind_static(GL_ARRAY_BUFFER, vb) ? uintptr_t(v - vb->data.data()) : reinterpret_cast<uintptr_t>(v);
    if (bind_static(GL_ELEMENT_ARRAY_BUFFER, ib))
        indices = reinterpret_cast<const void*>(static_cast<const uint8_t*>(indices) - ib->data.data());
    layout(address);
    ++issued;
    GLenum mode = GL_TRIANGLES;
    switch (p) {
    case GpuPrimitive::kPointList:
        mode = GL_POINTS;
        break;
    case GpuPrimitive::kLineList:
        mode = GL_LINES;
        break;
    case GpuPrimitive::kLineStrip:
        mode = GL_LINE_STRIP;
        break;
    case GpuPrimitive::kTriangleStrip:
        mode = GL_TRIANGLE_STRIP;
        break;
    case GpuPrimitive::kTriangleFan:
        mode = GL_TRIANGLE_FAN;
        break;
    default:
        break;
    }
    if (indexed)
        glDrawElements(mode, elements(p, n), GL_UNSIGNED_SHORT, indices);
    else
        glDrawArrays(mode, 0, elements(p, n));
    ++draws;
    return kResultOk;
}
} // namespace
bool draw_hud(GpuTexture* texture, const void* vertices, unsigned count, const uint16_t* indices, bool text)
{
    if (!mobile::enabled || !state().programs[hudSlot] || !count || count % 4 || !indices || !state().target)
        return false;
    RETINA_TIME(text ? retina::text : retina::sprite);
    if (submit<hudSlot>(GpuPrimitive::kTriangleList, count / 2, static_cast<const uint8_t*>(vertices), 28,
                     indices, nullptr, nullptr, 0, count, texture) != kResultOk)
        return false;
    if (text)
        mobile::stats.glyphs += count / 4;
    else
        ++mobile::stats.sprites;
    return true;
}
bool draw_effect(Effect pass, GpuTexture* texture, const void* quad)
{
    RETINA_TIME(retina::effect);
    if (!mobile::enabled || !state().programs[effectSlot] || !state().target ||
        (texture && texture->image == state().target->image) || (!texture && pass != Effect::Flat))
        return false;
    const unsigned stride = pass == Effect::Flat ? 20 : pass == Effect::Picture ? 24 : 28;
    if (submit<effectSlot>(GpuPrimitive::kTriangleStrip, 2, static_cast<const uint8_t*>(quad), stride,
                           nullptr, nullptr, nullptr, 0, 4, texture, pass) != kResultOk)
        return false;
    ++mobile::stats.effects;
    return true;
}
bool draw_blur(GpuTexture* texture, const void* quad, const BlurKernel& kernel)
{
    RETINA_TIME(retina::effect);
    if (!mobile::enabled || !state().programs[blurSlot] || !texture || !state().target ||
        texture->image == state().target->image)
        return false;
    if (submit<blurSlot>(GpuPrimitive::kTriangleStrip, 2, static_cast<const uint8_t*>(quad), 28,
                        nullptr, nullptr, nullptr, 0, 4, texture, Effect::Copy, &kernel) != kResultOk)
        return false;
    ++mobile::stats.effects;
    return true;
}
bool draw_card(const uint8_t* vertices, unsigned count, unsigned stride, unsigned format,
               const GpuIndexBuffer* indices, unsigned triangles)
{
    auto& s = state();
    if (!mobile::enabled || !s.programs[trailSlot] || !s.target || !s.bound.pixel ||
        s.bound.pixel->program.program != PixelProgram::kTextureVertexX4 || !s.bound.textures[0] ||
        !indices || indices->locked || indices->format != kFormatIndex16 || uint64_t(triangles) + 2u > indices->data.size() / 2)
        return false;
    if (!((stride == 36 && format == (kFvfXyz | kFvfNormal | kFvfDiffuse | kFvfTex1)) ||
          (stride == 24 && format == (kFvfXyz | kFvfDiffuse | kFvfTex1))))
        return false;
    return submit<trailSlot>(GpuPrimitive::kTriangleStrip, triangles, vertices, stride, indices->data.data(),
                             nullptr, nullptr, 0, count) == kResultOk;
}
static bool draw_trail(mobile_particles::Shape shape, const uint8_t* data, unsigned stride, unsigned n)
{
    using mobile_particles::Shape;
    auto& s = state();
    if (!mobile::enabled || !s.programs[trailSlot] || !s.target || !s.bound.pixel || !data || !n)
        return false;
    const auto shader = s.bound.pixel->program;
    const auto program = unsigned(shader.program);
    if (stride == 16) {
        if (shader.program != PixelProgram::kVertexFactor)
            return false;
    } else if (stride != 24 || !s.bound.textures[0] ||
               (program != 1 && program != 4 && program != 5 && program != 6 &&
                (program != 7 || shader.material_passes > 1)))
        return false;
    const auto primitive = shape == Shape::Lines ? GpuPrimitive::kLineList : GpuPrimitive::kTriangleList;
    const auto* indices = shape == Shape::Quads ? mobile_particles::quad_indices(n / 2) : nullptr;
    if (shape == Shape::Quads && (!indices || n % 2))
        return false;
    if (submit<trailSlot>(primitive, n, data, stride, indices, nullptr, nullptr, 0, indices ? 2 * n : 0) != kResultOk)
        return false;
    ++mobile::stats.trails;
    return true;
}
static DisplayHooks display;
bool install(SDL_Window* window, DisplayHooks hooks)
{
    glstate::reset();
    display = hooks;
    if (!SDL_GL_CreateContext(window))
        return false;
    GLint drawable = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &drawable);
    state().drawable = drawable;
    SDL_Log("GLES %s framebuffer=%d", glGetString(GL_RENDERER), drawable);
#ifdef IPAD_CITY_ROUTE
    SDL_Log("city timer_query=%d", int(SDL_GL_ExtensionSupported("GL_EXT_disjoint_timer_query")));
#endif
    static Context ctx;
    install_gpu(gpu());
    install_gpu_context(ctx);
    install_ui_backend(ui_backend());
    return true;
}
long GlesGpu::draw(GpuPrimitive p, uint32_t first, uint32_t n)
{
    auto src = state().bound.sources[0];
    if (!src.buffer || !src.stride ||
        uint64_t(first) + elements(p, n) > (src.buffer->data.size() - src.offset) / src.stride)
        return kResultInvalidCall;
    return submit(p, n, src.buffer->data.data() + src.offset + first * src.stride, src.stride, nullptr, src.buffer);
}
long GlesGpu::draw_indexed(GpuPrimitive p, int32_t base, uint32_t min, uint32_t vertices, uint32_t first, uint32_t n)
{
    auto src = state().bound.sources[0];
    auto* idx = state().bound.indices;
    int64_t at = int64_t(src.offset) + int64_t(base) * src.stride;
    if (!src.buffer || !idx || at < 0 || idx->format != kFormatIndex16 || !src.stride ||
        uint64_t(first) + elements(p, n) > idx->data.size() / 2 ||
        at + (uint64_t(min) + vertices) * src.stride > src.buffer->data.size())
        return kResultInvalidCall;
    return submit(p, n, src.buffer->data.data() + at, src.stride, idx->data.data() + 2 * first, src.buffer, idx, min,
                  vertices);
}
long GlesGpu::draw_from_memory(GpuPrimitive p, uint32_t n, const void* v, uint32_t stride)
{
    return submit(p, n, static_cast<const uint8_t*>(v), stride);
}
long GlesGpu::draw_indexed_from_memory(GpuPrimitive p, uint32_t min, uint32_t vertices, uint32_t n, const void* i,
                                       uint32_t fmt, const void* v, uint32_t stride)
{
    if (!i || fmt != kFormatIndex16)
        return kResultInvalidCall;
    return submit(p, n, static_cast<const uint8_t*>(v), stride, i, nullptr, nullptr, min, vertices);
}
long GlesGpu::begin_scene() { return kResultOk; }
long GlesGpu::end_scene()
{
    flush_batch();
    return kResultOk;
}
long GlesGpu::clear(uint32_t count, const GpuRect* rects, uint32_t flags, uint32_t c, float z, uint32_t stencil)
{
    finish_target();
    use_target();
    glClearColor(((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f, (c >> 24) / 255.f);
    glstate::depthMask(GL_TRUE);
    glClearDepthf(z);
    glClearStencil(stencil);
    auto mask = (flags & kClearTarget ? GL_COLOR_BUFFER_BIT : 0) | (flags & kClearDepth ? GL_DEPTH_BUFFER_BIT : 0) |
                (flags & kClearStencil ? GL_STENCIL_BUFFER_BIT : 0);
    if (!count)
        glClear(mask);
    else {
        glstate::capability(GL_SCISSOR_TEST, true);
        for (unsigned i = 0; i < count; ++i) {
            auto r = rects[i];
            auto& target = *state().target->image;
            auto scale = target.scaleEighths;
            int y = state().target == state().back ? int(target.desc.height) - r.bottom : r.top;
            glScissor(scaled(r.left, scale), scaled(y, scale), scaled(r.right, scale) - scaled(r.left, scale),
                      scaled(y + r.bottom - r.top, scale) - scaled(y, scale));
            glClear(mask);
        }
        glstate::capability(GL_SCISSOR_TEST, false);
    }
    return kResultOk;
}
static void draw_controls(const ControlOverlay& controls)
{
    auto& s = state();
    if (!s.programs[hudSlot] || !controls.width || !controls.height) return;
    const bool fast=fast_hud() && s.programs[controlsSlot];
    const unsigned programSlot=fast ? controlsSlot : hudSlot;
    const auto& u = locations[programSlot];
    const auto density = s.back->image->scaleEighths;
    glstate::viewport(0, 0, scaled(s.settings.width, density), scaled(s.settings.height, density));
    glstate::useProgram(s.programs[programSlot]);
    glUniform4f(u.viewport, .5f, .5f, controls.width, controls.height);
    if (!fast) {
        glUniform1i(u.offscreen, 0);
        glUniform1i(u.textured, 1);
        glUniform1f(u.cutoff, 0);
    }
    glstate::capability(GL_DEPTH_TEST, false);
    glstate::capability(GL_STENCIL_TEST, false);
    glstate::capability(GL_SCISSOR_TEST, false);
    glstate::capability(GL_CULL_FACE, false);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glstate::capability(GL_BLEND, true);
    glstate::blendEquation(GL_FUNC_ADD);
    glstate::blendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glstate::activeTexture(GL_TEXTURE0);
    glstate::bindBuffer(GL_ARRAY_BUFFER, 0);
    for (unsigned a = 0; a < 3; ++a) glstate::attribute(a, true);
    auto draw = [&](unsigned slot, const ControlPage& page) {
        if (!page.count || !page.pixels) return;
        auto& texture = s.controlTextures[slot];
        if (!texture) {
            glGenTextures(1, &texture);
            glstate::bindTexture(GL_TEXTURE_2D, texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        } else glstate::bindTexture(GL_TEXTURE_2D, texture);
        if (s.controlVersions[slot] != page.version) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, page.width, page.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, page.pixels);
#ifdef IPAD_NOOP_COMPARE
            if (!noop::active)
#endif
                s.controlVersions[slot] = page.version;
        }
#ifdef IPAD_HUD_COMPARE
        ++hud_probe::counts.controls;
        if (fast) ++hud_probe::counts.fastControls;
#endif
        auto submitPage = [&]<bool compact>() {
            constexpr int channels=compact ? 1 : 4;
            struct Vertex { float x, y, colour[channels], u, v; };
            Vertex vertices[6 * std::tuple_size_v<decltype(page.quads)>];
            unsigned count = 0;
            for (unsigned i = 0; i < page.count; ++i) {
                const auto& q = page.quads[i];
                for (int corner : {0, 1, 2, 2, 1, 3}) {
                    float dx = corner & 1 ? q.w : 0, dy = corner & 2 ? q.h : 0;
                    auto& v=vertices[count++];
                    v.x=q.x+dx;
                    v.y=q.y+dy;
                    for (auto& c:v.colour) c=compact ? q.opacity : q.opacity*.5f;
                    v.u=(q.u+dx)/page.width;
                    v.v=(q.v+dy)/page.height;
                }
            }
            glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), vertices);
            glVertexAttribPointer(1, channels, GL_FLOAT, GL_FALSE, sizeof(Vertex), vertices[0].colour);
            glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), &vertices[0].u);
            glDrawArrays(GL_TRIANGLES, 0, count);
        };
        if (fast) submitPage.template operator()<true>();
        else submitPage.template operator()<false>();
    };
    draw(0, controls.buttons);
    draw(1, controls.status);
    invalidate_draw_state();
}

long GlesGpu::present()
{
    finish_target();
    static unsigned frames;
#ifdef IPAD_NATIVE_ONLY
    static uint64_t blockedTotal;
    blockedTotal += mobile::stats.blocked;
    if (frames % 120 == 0 || mobile::stats.blocked)
        SDL_Log("native-only: frames=%u blocked_total=%llu", frames + 1, static_cast<unsigned long long>(blockedTotal));
#endif
    glstate::bindFramebuffer(GL_FRAMEBUFFER, state().drawable);
    if (display.controls) {
        if (auto* controls = display.controls()) draw_controls(*controls);
    }
    if (++frames <= 5 || frames % 300 == 0)
        SDL_Log("frame %u draws=%u GL=%x", frames, draws, glGetError());
#ifdef IPAD_GPU_PROFILE
    trace::checkpoint(2);
#endif
#ifdef IPAD_ISOLATE
#ifdef IPAD_FACADES
    if(island::manualView && (island::walk_cache::sweep || island::boxes::capture>=0)){
        namespace wc=island::walk_cache;
        if(wc::sweep)island::boxes::capture=int(wc::sweep+wc::step);
        GLint depth=0;glGetIntegerv(GL_DEPTH_BITS,&depth);
        SDL_Log("manual snap %d depth=%d near=%u",island::boxes::capture,depth,wc::nearPlane);
        island::beforeSwap(state().drawable);
        if(wc::sweep && ++wc::step==6)wc::sweep=0;
    }else
#endif
    if (island::burst) island::beforeSwap(state().drawable);
#endif
    const auto beforeSwap = SDL_GetTicksNS();
    if (frames % 120 == 0)
        SDL_Log("world %s submitted=%u native=%u batches=%u compiled=%u total=%u candidates=%u visible=%u nodes=%u select_ms=%.2f opaque_ms=%.2f "
                "late_total=%u late_candidates=%u late_visible=%u late_native=%u late_batches=%u late_ms=%.2f", mobile::enabled ? "mobile" : "classic",
                mobile::stats.submitted, mobile::stats.accepted, mobile::stats.batches, mobile::stats.compiled,
                mobile::stats.total, mobile::stats.candidates, mobile::stats.visible, mobile::stats.nodes,
                mobile::stats.selectNs * 1e-6, mobile::stats.opaqueNs * 1e-6,
                mobile::stats.lateTotal, mobile::stats.lateCandidates, mobile::stats.lateVisible, mobile::stats.lateAccepted,
                mobile::stats.lateBatches, mobile::stats.lateNs * 1e-6);
    const auto nativeBatches = mobile::stats.issued;
    draws += mobile::stats.accepted + mobile::stats.direct;
    const bool switching = mobile::enabled != mobile::requested;
    static Uint64 previous, outside, render, swap;
    static unsigned samples, totalDraws, totalIssued, totalSkipped, totalRejected;
    static unsigned sprites, oversized, reducedSprites, composites, particleCalls;
    static Uint64 slowest;
    // SDL UIKit presents the currently bound renderbuffer. A depth buffer may
    // still be bound after creating an intermediate scene target.
    auto* window = sys::sdl_window();
    auto props = SDL_GetWindowProperties(window);
    auto color = SDL_GetNumberProperty(props, SDL_PROP_WINDOW_UIKIT_OPENGL_RENDERBUFFER_NUMBER, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(color));
#ifdef IPAD_JUMP_TRACE
    trace::capture();
#endif
#ifdef IPAD_CITY_ROUTE
    trace::mark(trace::Boundary::present);
#endif
#ifdef IPAD_SWAP_PROBE
    // Alternate entire legs, including their warm-up. The opposite build
    // complements the pattern without switching modes within a timed leg.
    auto& probe = retina::current;
    const auto t = trace::tick;
    probe.sync = IPAD_SWAP_PROBE != 2 && t >= 300 && t < 3900 && ((((t-300)/240)&1u) != IPAD_SWAP_PROBE);
    const auto startSync = SDL_GetTicksNS();
    if (probe.sync) glFinish();
    const auto startPresent = SDL_GetTicksNS();
    const bool ok = SDL_GL_SwapWindow(window);
    const auto endPresent = SDL_GetTicksNS();
    probe.finishNs = startPresent-startSync;
    probe.presentNs = endPresent-startPresent;
    probe.ok = ok;
    probe.error = glGetError();
#if IPAD_SWAP_PROBE == 2
    probe.viewports = glstate::reducedViewports;
    glstate::reducedViewports = 0;
#endif
#elif defined(IPAD_GL_STAGES)
    ++noop::frames;
    if (noop::mode == noop::Mode::finish || noop::mode == noop::Mode::offscreen) {
        const auto start = SDL_GetTicksNS();
        glFinish();
        noop::fenceNs += SDL_GetTicksNS() - start;
        ++noop::fences;
    }
    const bool submit = !noop::active && noop::mode != noop::Mode::offscreen;
    bool ok = submit ? SDL_GL_SwapWindow(window) : (++noop::swaps, true);
    if (!ok || (!noop::active && glGetError() != GL_NO_ERROR)) ++noop::errors;
#elif defined(IPAD_NOOP_COMPARE)
    bool ok = noop::active ? (++noop::swaps, true) : SDL_GL_SwapWindow(window);
#elif defined(IPAD_ISOLATE)
    bool ok = island::noSwap || SDL_GL_SwapWindow(window);
    if (island::burst && !ok) ++island::errors;
    if(island::mode=='J' && !island::arch::running){
        if(ok && !island::noSwap)++island::swaps;
        else{
            if(!island::errors)SDL_Log("drive swap failure tick=%u %s",island::tick,SDL_GetError());
            ++island::errors;
        }
    }
#else
    bool ok = SDL_GL_SwapWindow(window);
#endif
#ifdef ISLAND_GLES_AUDIT
    island::audit::boundary();
    island::capture::boundary();
#endif
    glstate::reset();
#ifdef IPAD_LAYER_COMPARE
    ++mobile::layer_probe::counts.frames;
    if (glGetError() != GL_NO_ERROR) ++mobile::layer_probe::counts.errors;
#elif defined(IPAD_CACHE_COMPARE)
    ++glstate::counts.frames;
#elif defined(IPAD_BATCH_COMPARE)
    ++mobile::batch_probe::counts.frames;
    if (glGetError() != GL_NO_ERROR) ++mobile::batch_probe::counts.errors;
#elif defined(IPAD_STREAM_COMPARE)
    mobile::stream_probe::advance();
#endif
#ifdef IPAD_DYNAMIC_BATCH
    mobile::dynamic_stream::advance();
#endif
    const auto now = SDL_GetTicksNS();
#ifdef IPAD_CITY_ROUTE
    trace::mark(trace::Boundary::end);
#endif
#ifdef IPAD_FACADES
#ifdef IPAD_RASTER_TEST
    if(island::walk_cache::benchmark){
        namespace wc=island::walk_cache;
        namespace rt=render::raster_test;
        using enum wc::Probe;
        static constexpr wc::Probe plan[]={control,lateOff,control,decalsOff,control,layersOff,control,
            shadowsOff,control,farOff,control,constant,control,tiny,control,nearLate,control,farLate,control};
        static constexpr wc::Probe details[]={control,noOffset,control,lateBias,control,opaqueBias,control,
            farBias,control,shared,control,separate,control,lateNonBias,control,lateFlat,control,lateBlend,control};
        static_assert(std::size(details)==std::size(plan));
        static unsigned block{}, step{};
        constexpr unsigned warmup=26, length=94;
        static char samples[length][240];
        if(step>=warmup){
            const auto& m=mobile::stats;
            const auto& c=rt::counts;
            bool valid=ok && previous && firstDraw>=previous && beforeSwap>=firstDraw;
            snprintf(samples[step-warmup],240,"probe frame %u %u %d %.5f %.5f %.5f %.5f %.5f %.5f %u %u %u %u %u %u %u %u %u",
                block,unsigned(wc::probe),int(valid),(firstDraw-previous)*1e-6,(beforeSwap-firstDraw)*1e-6,
                (now-beforeSwap)*1e-6,m.selectNs*1e-6,m.opaqueNs*1e-6,m.lateNs*1e-6,
                issued+nativeBatches+particles::calls+particles::layers,m.visible,m.lateVisible,m.shadows,
                c.draws,c.elements,c.multi,c.changed,m.blocked);
        }
        rt::counts={};
        if(++step==warmup+length){
            for(auto& line:samples)fprintf(stderr,"%s\n",line);
            SDL_Log("probe block %u mode=%u",block,unsigned(wc::probe));
            step=0;
            if(++block==std::size(plan)){
                wc::benchmark=false;
                wc::probe=control;
                SDL_Log("probe complete");
            }else wc::probe=wc::detail?details[block]:plan[block];
            rt::test=wc::probe==constant?rt::flat:wc::probe==tiny?rt::tiny:rt::normal;
            if(wc::probe==shared)rt::test=rt::sharedTexture;
            if(wc::probe==separate)rt::test=rt::switches;
            rt::variant=rt::test!=rt::normal && wc::probe!=separate;
        }
    }
#endif
    if(auto& t=mobile_particles::tourStats;t.active && ok && previous && beforeSwap>=previous){
        const uint64_t dt=now-previous;
        if(t.count<128)t.frameUs[t.count]=unsigned(dt/1000);
        ++t.count;t.ns+=dt;t.swap+=now-beforeSwap;t.worst=std::max(t.worst,dt);
        t.calls+=issued+nativeBatches+particles::calls+particles::layers;
        t.sprites+=mobile_particles::sprites;t.large+=mobile_particles::oversized;
        t.peak=std::max(t.peak,mobile_particles::oversized);
        t.slow+=dt>24000000;
    }
    if(island::walk_profile::active && ok && previous && firstDraw>=previous && beforeSwap>=firstDraw){
        island::walk_profile::record(firstDraw-previous,beforeSwap-firstDraw,now-beforeSwap,
            mobile::stats.selectNs,mobile::stats.opaqueNs,mobile::stats.lateNs,
            issued+nativeBatches+particles::calls+particles::layers,mobile_particles::sprites,
            mobile::stats.visible,mobile::stats.lateVisible);
    }
#endif
    if (previous && draws && firstDraw >= previous && now - previous < SDL_NS_PER_SECOND) {
#ifdef IPAD_JUMP_TRACE
#ifdef IPAD_GURNEY
        trace::presented = ok;
#endif
#ifdef IPAD_ISOLATE
        if (!island::burst)
#endif
        trace::frame(firstDraw - previous, beforeSwap - firstDraw, now - beforeSwap,
                     issued + nativeBatches + particles::calls + particles::layers);
#endif
        outside += firstDraw - previous;
        render += beforeSwap - firstDraw;
        swap += now - beforeSwap;
        totalDraws += draws;
        totalIssued += issued + nativeBatches + particles::calls + particles::layers;
        reducedSprites += particles::rendered;
        composites += particles::layers;
        particleCalls += particles::calls;
        totalSkipped += skipped;
        totalRejected += mobile_range::rejected;
        sprites += mobile_particles::sprites;
        oversized += mobile_particles::oversized;
        slowest = std::max(slowest, now - previous);
#ifdef IPAD_RETINA_PROFILE
        for (unsigned i=0; i<retina::count; ++i) {
            retina::total.ns[i] += retina::current.ns[i];
            retina::total.calls[i] += retina::current.calls[i];
        }
#endif
        ++samples;
    }
    const auto& settings = state().settings;
    unsigned width = scaled(settings.width, sceneScale), height = scaled(settings.height, sceneScale);
    if (samples >= 60) {
        double unit = 1e-6 / samples;
#ifdef IPAD_RETINA_PROFILE
#ifdef IPAD_RETINA_RGB565
        SDL_Log("rgb565 %u %llu %llu %u %.3f", packedUploads, (unsigned long long)packedPixels,
                (unsigned long long)worldPixels, packedErrors, packingNS * 1e-6);
#endif
#ifdef IPAD_INDEX_CONTROL
        SDL_Log("index control GL=%x", glGetError());
#endif
#ifdef IPAD_PVRTC
        SDL_Log("pvrtc %u %llu %llu %u GL=%x", pvrtc::uploads, (unsigned long long)pvrtc::pixels,
                (unsigned long long)pvrtc::worldPixels, pvrtc::errors, glGetError());
#elif defined(IPAD_PVBASE)
        SDL_Log("pvbase GL=%x",glGetError());
#endif
#ifdef IPAD_COMPILED_MATERIAL
        namespace cm = mobile::compiled;
        SDL_Log("matcache %u %u %u %u %u %u %u GL=%x",cm::requests,cm::fills,cm::hits,
                cm::animatedFills,cm::animatedHits,cm::checks,cm::errors,glGetError());
#elif defined(IPAD_MATERIAL_CONTROL)
        SDL_Log("matbase GL=%x",glGetError());
#endif
#ifdef IPAD_POSITION_PROBE
        namespace pos = mobile::position16;
#ifdef IPAD_POSITION16
        constexpr unsigned stride = sizeof(pos::Packed);
#else
        constexpr unsigned stride = sizeof(mobile::Vertex);
#endif
        SDL_Log("positionprobe %u %u %u %u %u %.6f GL=%x",stride,pos::uploads,pos::vertices,
                pos::draws,pos::rejected,25.4*std::sqrt(pos::worst2),glGetError());
#endif
        auto& t = retina::total;
        SDL_Log("retina60 %u %u %u %u %.5f %u %.5f %u %.5f %u %.5f %u", width, height,
                unsigned(directRequested), mobile_range::metres, t.ns[0]*unit, t.calls[0],
                t.ns[1]*unit, t.calls[1], t.ns[2]*unit, t.calls[2], t.ns[3]*unit, t.calls[3]);
#endif
        if (mobile_particles::divisor()>1)
            SDL_Log("particles %s: sprites=%.1f reduced=%.1f calls=%.1f layers=%.1f", mobile_particles::name(), double(sprites)/samples,
                    double(reducedSprites)/samples, double(particleCalls)/samples, double(composites)/samples);
        SDL_Log("scene %ux%u pre-draw %.2f ms drawing %.2f ms swap %.2f ms draws %u issued %u cached %u range_m %u "
                "culled %u particles %s sprites %u oversized %u worst_ms %.2f world %s",
                width, height, outside * unit, render * unit, swap * unit, totalDraws / samples, totalIssued / samples,
                totalSkipped / samples, mobile_range::metres, totalRejected / samples, mobile_particles::name(),
                sprites / samples, oversized / samples, slowest * 1e-6, mobile::enabled ? "mobile" : "classic");
    }
#ifdef IPAD_RETINA_PROFILE
    retina::current = {};
#ifdef IPAD_SIZE_PROBE
    mobile::size_probe::current = {};
#endif
#endif
    mobile::stats = {};
    previous = now;
    draws = issued = skipped = 0;
    if (ok)
        display.presented(width, height);
#ifdef IPAD_SCENE_EIGHTHS
    // Keep a framebuffer fallback to full resolution if allocation failed.
    const unsigned nextScale = sceneScale;
#else
    unsigned nextScale = display.sceneEighths();
#ifdef IPAD_GPU_PROFILE
    if (trace::probe == trace::Probe::smallScene)
        nextScale = 5;
#endif
#endif
    mobile_range::rejected = 0;
    particles::rendered = particles::layers = particles::calls = 0;
    mobile_particles::sprites = mobile_particles::oversized = 0;
    if (switching || samples >= 60 || nextScale != sceneScale || mobile_range::requested != mobile_range::metres ||
        mobile_particles::requested != mobile_particles::mode) {
#ifdef IPAD_RETINA_PROFILE
        retina::total = {};
#endif
        mobile_particles::mode = mobile_particles::requested;
        reducedSprites = composites = particleCalls = sprites = oversized = 0;
        slowest = 0;
        mobile_range::metres = mobile_range::requested;
        totalRejected = 0;
        samples = totalDraws = totalIssued = totalSkipped = 0;
        outside = render = swap = 0;
    }
    mobile::enabled = mobile::requested;
    sceneScale = nextScale;
    if (state().back) state().back->image->scaleEighths = std::max(8u, nextScale);
    if (frames == 100 || frames == 300)
        SDL_Log("present color=%d ok=%d GL=%x", int(color), ok, glGetError());
    return ok ? kResultOk : kResultFail;
}
long GlesGpu::copy_surface(GpuSurface* src, const GpuRect* a, GpuSurface* dst, const GpuRect* b, uint32_t)
{
    if (!src || !dst || dst == state().back || src == dst)
        return kResultInvalidCall;
    invalidate_draw_state();
    auto* old = state().target;
    state().target = src;
    use_target();
    state().target = old;
    upload(*dst->image);
    auto d = dst->image->desc;
    auto w = b ? b->right - b->left : int(d.width), h = b ? b->bottom - b->top : int(d.height);
    if (a && (a->right - a->left != w || a->bottom - a->top != h))
        return kResultInvalidCall;
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, b ? b->left : 0, b ? b->top : 0, a ? a->left : 0, a ? a->top : 0, w, h);
    return kResultOk;
}
long GlesGpu::read_render_target(GpuSurface*, GpuSurface*) { return kResultFail; }
long GlesGpu::read_front_buffer(GpuSurface*) { return kResultFail; }
long GlesGpu::save_surface_jpeg(const char*, GpuSurface*) { return kResultFail; }
void GlesGpu::set_gamma_ramp(const GpuGammaRamp&) {}
long GlesGpu::create_occlusion_query(GpuQuery** q)
{
    *q = nullptr;
    return kResultFail;
}
long GlesGpu::begin_query(GpuQuery*) { return kResultFail; }
long GlesGpu::end_query(GpuQuery*) { return kResultFail; }
long GlesGpu::query_result(GpuQuery*, void*, uint32_t, uint32_t) { return kResultFail; }
uint32_t GlesGpu::release_query(GpuQuery* q) { return release(q); }
} // namespace render::gles
namespace render::mobile {
bool draw_billboard(const uint8_t* vertices, unsigned count, unsigned stride, unsigned format,
                    const GpuIndexBuffer* indices, unsigned triangles)
{
    return gles::draw_card(vertices, count, stride, format, indices, triangles);
}
bool native_only()
{
#ifdef IPAD_NATIVE_ONLY
    return true;
#else
    return false;
#endif
}
bool current_view(View& result)
{
    auto& s = gles::state();
    if (!s.target || !s.made)
        return false;
    const auto& b = gles::gpu().state_block();
    auto vp = b.viewport;
    if (!vp.width)
        gles::gpu().get_viewport(&vp);
    if (!vp.width || !vp.height)
        return false;
    if (!gles::draws && !stats.accepted && !stats.direct)
        gles::firstDraw = SDL_GetTicksNS();
    const auto scale = s.target == s.back ? s.back->image->scaleEighths : gles::sceneScale;
    const auto y = s.target == s.back ? s.target->image->desc.height - vp.y - vp.height : vp.y;
    result = {b.transforms[0],
              b.transforms[1],
              b.transforms[2],
              gles::scaled(vp.x, scale),
              gles::scaled(y, scale),
              gles::scaled(vp.width, scale),
              gles::scaled(vp.height, scale),
              s.target != s.back};
    return true;
}
} // namespace render::mobile

namespace render::mobile_particles {
bool draw_group_stream(const uint8_t* vertices,unsigned stride,unsigned quads)
{
    return gles::draw_trail(Shape::Quads,vertices,stride,quads*2);
}
bool draw_stream(Shape shape, GpuVertexBuffer* buffer, unsigned first, unsigned stride, unsigned primitives)
{
    if (!buffer || buffer->locked || (stride != 16 && stride != 24))
        return false;
    const uint64_t count = uint64_t(primitives) * (shape == Shape::Triangles ? 3 : 2);
    if (!count || first + count > buffer->data.size() / stride)
        return false;
    return gles::draw_trail(shape, buffer->data.data() + first * stride, stride, primitives);
}
bool draw_triangles(const void* vertices, unsigned triangles)
{
    return gles::draw_trail(Shape::Triangles, static_cast<const uint8_t*>(vertices), 16, triangles);
}
} // namespace render::mobile_particles
