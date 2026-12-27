#ifdef IPAD_RASTER_TEST
#include "render_mobile/gles/raster_test.h"
#endif
#include "render_mobile/gles/state_batch.h"
#ifdef IPAD_LAYER_CPU_COMPARE
#include "render_mobile/gles/layer_cpu_probe.h"
#endif
#include "render_mobile/world.h"
#include <cstdlib>
#include <cstring>
#include "residency_probe.h"
#include "render_mobile/gles/world_probe.h"
#include "transform.h"
#include "client_layout.h"
#include "layer_shader.h"
#include "discard_probe.h"
#include "gles_state.h"
#include <SDL3/SDL.h>
#include <unordered_map>
#ifdef IPAD_WALK_GROUP
#include "platform/walk_cache.h"
#endif
#ifdef IPAD_LAYER_UV16
#include <cstring>
#endif
#include "wait_trace.h"
#include "state_commands.h"
#include "stream_probe.h"
#if defined(IPAD_BATCH_COMPARE) || defined(THUG2_STATIC_STRIPS)
#include "batch_probe.h"
#include "render_mobile/static_strip.h"
#include "render_mobile/strip_batch.h"
#include <algorithm>
#endif

namespace render::gles {
GLuint compile_shader(GLenum type, const char* source);
}
namespace render::mobile {
#ifdef THUG2_RESIDENT_STRIPS
void StaticStrips::release()
{
    if (buffers[0] || buffers[1]) {
        if (SDL_GL_GetCurrentContext()) glstate::deleteBuffers(2, buffers);
        buffers[0] = buffers[1] = 0;
    }
}

#ifdef IPAD_LAYER_UV16
constexpr float uvScale = 2048.f;
// Only the trailing float2 sets change. Position, normal and colour offsets
// stay identical, including when a reflection reads the normal instead of UV.
static bool append_fixed_uv(std::vector<uint8_t>& dst, const MeshView& mesh)
{
    if ((mesh.uv != 16 && mesh.uv != 28) || mesh.colour != mesh.uv - 4 ||
        mesh.stride <= mesh.uv || (mesh.stride - mesh.uv) % 8)
        return false;
    const auto start = dst.size();
    const unsigned stride = mesh.uv + (mesh.stride - mesh.uv) / 2;
    dst.resize(start + size_t(mesh.count) * stride);
    for (unsigned i = 0; i < mesh.count; ++i) {
        auto* out = dst.data() + start + i * stride;
        auto* in = mesh.bytes.data() + i * mesh.stride;
        std::memcpy(out, in, mesh.uv);
        for (unsigned j = mesh.uv; j < mesh.stride; j += 4) {
            float value;
            std::memcpy(&value, in + j, sizeof(value));
            // The existing UV matrix undoes this scale. Reject a whole page
            // before casting out-of-range or non-finite inputs to int16_t.
            const float scaled = value * uvScale;
            if (!(scaled >= -32768.f && scaled <= 32767.f)) {
                dst.resize(start);
                return false;
            }
            const auto fixed = int16_t(scaled + (scaled < 0 ? -.5f : .5f));
            std::memcpy(out + mesh.uv + (j - mesh.uv) / 2, &fixed, sizeof(fixed));
        }
    }
    return true;
}
#endif

void StaticStrips::upload()
{
    if (pages.empty() || !SDL_GL_GetCurrentContext()) return;
    // Keep indices local to each page. Attribute pointers supply the page base.
    struct Offset {
        unsigned vertex, index;
#ifdef IPAD_LAYER_UV16
        bool fixedUV{};
#endif
    };
#ifdef IPAD_LAYER_UV16
    size_t original = 0, packedPages = 0;
#endif
    std::unordered_map<const StripBatch*, Offset> offsets;
    std::vector<uint8_t> vertices;
    std::vector<uint16_t> indices;
    for (auto& page : pages) {
        auto mesh = page.mesh();
        if (mesh.strip.empty()) continue;
        vertices.resize((vertices.size() + 3) & ~size_t{3});
        Offset offset{unsigned(vertices.size()), unsigned(indices.size()*sizeof(uint16_t))};
#ifdef IPAD_LAYER_UV16
        original += mesh.bytes.size();
        offset.fixedUV = append_fixed_uv(vertices, mesh);
        packedPages += offset.fixedUV;
        if (!offset.fixedUV)
#endif
            vertices.insert(vertices.end(), mesh.bytes.begin(), mesh.bytes.end());
        offsets.emplace(&page, offset);
        indices.insert(indices.end(), mesh.strip.begin(), mesh.strip.end());
    }
    if (indices.empty()) return;
    GLint oldVertex{}, oldIndex{};
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldVertex);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &oldIndex);
    glGenBuffers(2, buffers);
    glstate::bindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    glBufferData(GL_ARRAY_BUFFER, vertices.size(), vertices.data(), GL_STATIC_DRAW);
    glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size()*sizeof(uint16_t), indices.data(), GL_STATIC_DRAW);
    glstate::bindBuffer(GL_ARRAY_BUFFER, oldVertex);
    glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER, oldIndex);
    if (glGetError() != GL_NO_ERROR || !buffers[0] || !buffers[1]) {
#ifdef IPAD_BATCH_COMPARE
        ++batch_probe::uploadErrors;
#else
        SDL_Log("Level buffer upload failed, using client arrays");
#endif
        release();
        return;
    }
#ifdef IPAD_LAYER_UV16
    SDL_Log("layer_fixed_uv pages=%zu/%zu bytes=%zu/%zu",
            packedPages, offsets.size(), vertices.size(), original);
#endif
    for (auto& slice : slices) {
        if (!slice.page) continue;
        const auto offset = offsets.at(slice.page);
#ifdef IPAD_LAYER_UV16
        slice.fixedUV = offset.fixedUV;
#endif
        slice.vertexBuffer = buffers[0];
        slice.indexBuffer = buffers[1];
        slice.vertexOffset = offset.vertex;
        slice.indexOffset = offset.index + slice.first * sizeof(uint16_t);
    }
#ifdef IPAD_BATCH_COMPARE
    batch_probe::uploaded += vertices.size() + indices.size()*sizeof(uint16_t);
#endif
}
#endif
namespace {
struct Program {
    GLuint id{};
#ifdef IPAD_RASTER_TEST
    GLint sampler[4]{};
    unsigned selected[4]{0,1,2,3};
#endif
    glstate::Slot<std::array<float, 4>> lastWarp[4], lastTint[4], lastBounds[4];
    glstate::Slot<bool> inverted;
    glstate::Slot<unsigned> alpha;
    View previous{};
    bool hasTransform{};
    GLint clip{}, modelView{}, flip{}, cutoff{};
    std::array<GLint, 4> warp{}, tint{}, bounds{};
};
std::unordered_map<unsigned, Program> programs;
#ifdef IPAD_RASTER_TEST
decltype(programs) alternate;
decltype(programs) materialBanks[7];
#endif
bool opaque_base([[maybe_unused]] std::span<const Layer> layers)
{
#ifdef IPAD_DISCARD_COMPARE
    if (discard_probe::enabled && !layers.empty()) {
        const auto& base = layers.front().surface;
        const auto* image = reinterpret_cast<const gles::Image*>(base.texture);
        return base.alphaRef && base.textureAlpha && image && image->texture && !image->dirty &&
               !image->framebuffer && image->opaque;
    }
#endif
    return false;
}
bool compile(Program& p, std::span<const Layer> layers, bool opaque)
{
    auto src = layer_shader(layers, opaque, std::getenv("THUG2_WORLD_NO_DISCARD") != nullptr);
#ifdef IPAD_RASTER_TEST
    if (raster_test::simpleVertex()) {
        src.vertex="attribute vec3 position; uniform mat4 clip; uniform float flip; varying lowp vec4 diffuse;\n";
        std::string coords;
        for (unsigned i=0;i<layers.size();++i) {
            const auto n=std::to_string(i);
            src.vertex+="attribute vec2 uv"+n+"; varying mediump vec2 coord"+n+";\n";
            coords+="coord"+n+"=uv"+n+";";
        }
        src.vertex+="void main(){vec4 p=clip*vec4(position,1.0);"
                    "gl_Position=vec4(p.x,p.y*flip,2.0*p.z-p.w,p.w);diffuse=vec4(0.5);"+coords+"}";
    }
    namespace mp=island::matprobe;
    ++mp::compiled;
    if(mp::active>=mp::colour && mp::active<=mp::modulate)src.fragment=mp::shade(true);
    else if(mp::active==mp::noDiscard)src.fragment=layer_shader(layers,opaque,true).fragment;
    else if(mp::active==mp::base && layers.size()>1)src.fragment=layer_shader(layers.first(1),opaque).fragment;
    else if (raster_test::constant()) src.fragment=raster_test::flatShader();
    else if (raster_test::noSamples()) src.fragment=raster_test::substitute+src.fragment;
    else if (raster_test::baseOnly() && layers.size()>1)
        src.fragment=layer_shader(layers.first(1),opaque).fragment;
#endif
    auto v = gles::compile_shader(GL_VERTEX_SHADER, src.vertex.c_str());
    auto f = gles::compile_shader(GL_FRAGMENT_SHADER, src.fragment.c_str());
    if (v && f) {
        p.id = glCreateProgram();
        glAttachShader(p.id, v);
        glAttachShader(p.id, f);
        glBindAttribLocation(p.id, 0, "position");
        glBindAttribLocation(p.id, 1, "colour");
        for (unsigned i = 0; i < layers.size(); i++)
            glBindAttribLocation(p.id, 2 + i, ("uv" + std::to_string(i)).c_str());
        glLinkProgram(p.id);
    }
    if (v)
        glDeleteShader(v);
    if (f)
        glDeleteShader(f);
    GLint ok = 0;
    if (p.id)
        glGetProgramiv(p.id, GL_LINK_STATUS, &ok);
    if (!ok) {
        if (p.id)
            glstate::deleteProgram(p.id);
        p.id = 0;
        SDL_Log("Mobile layer shader unavailable key=%u", layer_key(layers, opaque));
        return false;
    }
    glstate::useProgram(p.id);
    auto loc = [&](const std::string& n) { return glGetUniformLocation(p.id, n.c_str()); };
    p.clip = loc("clip");
    p.modelView = loc("modelView");
    p.flip = loc("flip");
    p.cutoff = loc("cutoff");
    for (unsigned i = 0; i < layers.size(); i++) {
        auto n = std::to_string(i);
#ifdef IPAD_RASTER_TEST
        p.sampler[i]=loc("image"+n);
#endif
        glUniform1i(loc("image" + n), i);
        p.warp[i] = loc("warp" + n);
        p.tint[i] = loc("tint" + n);
        p.bounds[i] = loc("bounds" + n);
    }
    return true;
}
// Retire excess attributes before a smaller draw so GLES cannot read
// a previous client array.
void release_units(unsigned first, unsigned units)
{
    for (unsigned i = first; i < units; ++i) {
        glstate::attribute(2 + i, false);
#ifdef IPAD_RASTER_TEST
        // Unused units need no unbind in either placeholder leg.
        if (raster_test::placeholder() || raster_test::pool()) continue;
#endif
        glstate::activeTexture(GL_TEXTURE0 + i);
        glstate::bindTexture(GL_TEXTURE_2D, 0);
    }
}
void restore_layer_state(unsigned units, Blend blend)
{
    release_units(1, units);
    glstate::activeTexture(GL_TEXTURE0);
    glstate::depthMask(GL_TRUE);
    if (subtractive(blend))
        glstate::blendEquation(GL_FUNC_ADD);
    glstate::capability(GL_BLEND, false);
    gles::invalidate_draw_state();
}
ClientLayout client{};
unsigned pendingUnits{};
Blend pendingBlend{};
static bool issue_layers(Program&, const View&, const MeshView&, std::span<const Layer>, const StaticSlice* = nullptr);
#if defined(IPAD_BATCH_COMPARE) || defined(THUG2_STATIC_STRIPS)
// Own a copy before animation or skinning can reuse the scratch buffers.
// Program references remain valid until reset_layers flushes this queue.
struct LayerBatch {
#ifdef THUG2_STATIC_STRIPS
    StaticSlice range{};
#ifdef THUG2_RESIDENT_STRIPS
    VisibleStrips visible;
    bool join(const StaticSlice& next) {
        if (range.extend(next)) return true;
#ifdef IPAD_LAYER_GAPS
        if (!range.opaquePass || state[0].surface.blend != Blend::Replace || !state[0].surface.writeDepth)
            return false;
#elif defined(IPAD_BATCH_UNITS_ONLY)
        return false;
#else
        if (!state_batch::enabled) return false;
#endif
        // Same immutable vertex page and material, forward order only.
        if (!range.vertexBuffer || !visible.bridge(range, next)) return false;
#ifdef IPAD_STATE_BATCH_COMPARE
        ++state_batch::counts.bridges;
#endif
#ifdef IPAD_RESIDENCY_AUDIT
        if (residency::active) ++residency::bridges;
#endif
        return true;
    }
#endif
#else
    StripBatch strips;
#endif
    View camera{};
    Layers state{};
    unsigned count{};
    Program* program{};
    void flush() {
#ifdef THUG2_STATIC_STRIPS
        if (!range.page) return;
#ifdef THUG2_RESIDENT_STRIPS
        auto view = visible.finish(range);
        if (!visible.indices.empty()) {
            range.indexBuffer = 0;
#ifdef IPAD_STATE_BATCH_COMPARE
            state_batch::counts.gathered += visible.indices.size();
#endif
        }
        issue_layers(*program, camera, view, std::span(state).first(count), &range);
        visible.indices.clear();
#else
        issue_layers(*program, camera, range.mesh(), std::span(state).first(count), &range);
#endif
        range = {};
#else
        if (strips.empty()) return;
        issue_layers(*program, camera, strips.mesh(), std::span(state).first(count));
        strips.clear();
#endif
    }
    bool append(Program& p, const View& v, const MeshView& mesh,
                std::span<const Layer> layers, [[maybe_unused]] bool mayJoin,
                [[maybe_unused]] const StaticSlice* slice) {
#ifdef IPAD_BATCH_COMPARE
        auto& counters = batch_probe::counts;
        ++counters.strips;
#endif
#ifdef THUG2_STATIC_STRIPS
        if (range.page) {
#else
        if (!strips.empty()) {
#endif
            if (program == &p && count == layers.size() &&
                std::equal(layers.begin(), layers.end(), state.begin()) &&
                camera.world == v.world && camera.view == v.view && camera.projection == v.projection &&
                camera.x == v.x && camera.y == v.y && camera.width == v.width &&
                camera.height == v.height && camera.inverted == v.inverted &&
#ifdef THUG2_STATIC_STRIPS
#ifdef THUG2_RESIDENT_STRIPS
                slice && join(*slice)) {
#else
                slice && range.extend(*slice)) {
#endif
#else
                strips.append(mesh, layers[0].surface)) {
#endif
#ifdef IPAD_BATCH_COMPARE
                ++counters.merged;
                ++counters.layered;
#endif
#ifndef THUG2_STATIC_STRIPS
                counters.bytes += mesh.count * mesh.stride;
#endif
                return true;
            }
            flush();
        }
#ifdef THUG2_STATIC_STRIPS
        if (!slice) return false;
        range = *slice;
#else
        if (!mayJoin || !strips.append(mesh, layers[0].surface)) return false;
        counters.bytes += mesh.count * mesh.stride;
#endif
        camera = v;
        count = layers.size();
        program = &p;
        std::copy(layers.begin(), layers.end(), state.begin());
        return true;
    }
} batch;
#endif
} // namespace
void finish_layers()
{
    WORLD_DETAIL(layers);
#if defined(IPAD_BATCH_COMPARE) || defined(THUG2_STATIC_STRIPS)
    batch.flush();
#endif
    if (!pendingUnits) return;
#ifdef IPAD_LAYER_COMPARE
    layer_probe::Scope measure;
#endif
#ifdef THUG2_RESIDENT_STRIPS
    glstate::bindBuffer(GL_ARRAY_BUFFER, 0);
    glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
#endif
    restore_layer_state(pendingUnits, pendingBlend);
    client = {};
    pendingUnits = 0;
}
#ifdef IPAD_PREWARM
bool warm_layers(const View& view, std::span<const Layer> layers)
{
    if (programs.contains(layer_key(layers, opaque_base(layers)))) return false;
    // Use real texture formats, vertex attributes and render target. All three
    // positions coincide, so no colour or depth samples are written.
    struct Point {
        float xyz[3], normal[3];
        uint32_t colour;
        float uv[8];
    };
    static constexpr Point points[3] = {
        {{0,0,1},{0,1,0},0xffffffff,{}},
        {{0,0,1},{0,1,0},0xffffffff,{}},
        {{0,0,1},{0,1,0},0xffffffff,{}}
    };
    static constexpr uint16_t indices[] = {0, 1, 2};
    const MeshView mesh{{reinterpret_cast<const uint8_t*>(points), sizeof(points)}, indices,
                        3, sizeof(Point), offsetof(Point, colour), offsetof(Point, uv)};
    const bool ready = draw_layers(view, mesh, layers);
    finish_layers();
    return ready;
}
#endif
void reset_layers()
{
    finish_layers();
    for (auto& entry : programs)
        if (entry.second.id)
            glstate::deleteProgram(entry.second.id);
    programs.clear();
#ifdef IPAD_RASTER_TEST
    for (auto& entry : alternate)
        if (entry.second.id) glstate::deleteProgram(entry.second.id);
    alternate.clear();
    for(auto& bank:materialBanks){
        for(auto& entry:bank)if(entry.second.id)glstate::deleteProgram(entry.second.id);
        bank.clear();
    }
#endif
}
bool draw_layers(const View& v, const MeshView& mesh, std::span<const Layer> layers, [[maybe_unused]] bool mayJoin, [[maybe_unused]] const StaticSlice* slice)
{
    WORLD_DETAIL(layers);
#ifdef IPAD_WALK_GROUP
    if(island::walk_cache::probe==island::walk_cache::layersOff && layers.size()>1)
        layers=layers.first(1);
#endif
    if (layers.empty() || layers.size() > 4)
        return false;
    for (unsigned i = 0; i < layers.size(); ++i) {
        if (layers[i].reflection) {
            // XYZ followed by a float3 normal, validated by the adapter.
            if (mesh.stride < 24)
                return false;
        } else if (!layers[i].zeroUv && (mesh.uv > mesh.stride || mesh.stride - mesh.uv < 8 * (i + 1)))
            return false;
    }
#ifdef IPAD_LAYER_COMPARE
    layer_probe::Scope measure;
    if (pendingUnits) ++layer_probe::counts.continued;
    ++layer_probe::counts.draws;
#endif
    if (!pendingUnits)
        gles::invalidate_draw_state();
    const bool opaque = opaque_base(layers);
#ifdef IPAD_RASTER_TEST
    unsigned variant=island::matprobe::layerVariant();
    auto& bank = variant ? materialBanks[variant] : raster_test::alternateWorld() || raster_test::baseOnly() ? alternate : programs;
#else
    auto& bank = programs;
#endif
    auto [it, added] = bank.try_emplace(layer_key(layers, opaque));
    auto& p = it->second;
    if (added)
        compile(p, layers, opaque);
    if (!p.id) {
        finish_layers();
        return false;
    }
#if defined(IPAD_BATCH_COMPARE) || defined(THUG2_STATIC_STRIPS)
    if (batch_probe::enabled) {
        if (batch.append(p, v, mesh, layers, mayJoin, slice)) return true;
    }
#ifdef IPAD_BATCH_COMPARE
    else ++batch_probe::counts.strips;
#endif
#endif
    return issue_layers(p, v, mesh, layers);
}
namespace {
static bool issue_layers(Program& p, const View& v, const MeshView& mesh, std::span<const Layer> layers, [[maybe_unused]] const StaticSlice* slice)
{
    if (pendingUnits > layers.size())
        release_units(unsigned(layers.size()), pendingUnits);
    gles::use_target();
    glstate::useProgram(p.id);
#ifdef IPAD_RASTER_TEST
    glstate::viewport(v.x, v.y, raster_test::extent(v.width), raster_test::extent(v.height));
#else
    glstate::viewport(v.x, v.y, v.width, v.height);
#endif
    // These uniforms belong exclusively to this linked layer program.
    using glstate::Kind;
    if (!glstate::enabled || !p.hasTransform || p.previous.world != v.world ||
        p.previous.view != v.view || p.previous.projection != v.projection) {
        gles::upload_transform(p.clip, v.world.data(), v.view.data(), v.projection.data(), p.modelView);
        if (glstate::enabled) p.previous = v;
        p.hasTransform = glstate::enabled;
    }
    if (p.inverted.needs(v.inverted, Kind::layer)) glUniform1f(p.flip, v.inverted ? -1.f : 1.f);
#ifdef IPAD_FACADES
    Material opaque;
    if(island::arch::decal){
        opaque=layers[0].surface;opaque.blend=Blend::Replace;opaque.writeDepth=true;
    }
    const auto& base=island::arch::decal ? opaque : layers[0].surface;
#else
    auto& base = layers[0].surface;
#endif
#ifdef IPAD_DISCARD_COMPARE
    auto& counts = discard_probe::counts;
    ++counts.draws;
    if (base.alphaRef) {
        ++counts.tested;
        if (p.cutoff < 0) {
            ++counts.skipped;
            if (!opaque_base(layers)) ++counts.errors;
        }
    }
#endif
    if (p.cutoff >= 0 && p.alpha.needs(base.alphaRef, Kind::layer)) glUniform1f(p.cutoff, base.alphaRef / 255.f);
    glstate::capability(GL_DEPTH_TEST, true);
    glstate::depthFunc(GL_LEQUAL);
    glstate::depthMask(base.writeDepth ? GL_TRUE : GL_FALSE);
    glstate::frontFace(v.inverted ? GL_CCW : GL_CW);
    glstate::cullFace(GL_FRONT);
    if (base.twoSided)
        glstate::capability(GL_CULL_FACE, false);
    else
        glstate::capability(GL_CULL_FACE, true);
    bind_blend(base.blend, base.factor);
    const void* indexData = mesh.strip.data();
#ifdef THUG2_RESIDENT_STRIPS
    const bool gpu = slice && batch_probe::resident && slice->vertexBuffer;
    const bool gpuIndices = gpu && slice->indexBuffer;
#ifdef IPAD_BATCH_COMPARE
    if (slice) {
        if (gpu) ++batch_probe::counts.gpu;
        else if (batch_probe::resident) ++batch_probe::counts.missed;
        else ++batch_probe::counts.client;
    }
#endif
    glstate::bindBuffer(GL_ARRAY_BUFFER, gpu ? slice->vertexBuffer : 0);
    glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpuIndices ? slice->indexBuffer : 0);
    const uintptr_t address = gpu ? slice->vertexOffset : reinterpret_cast<uintptr_t>(mesh.bytes.data());
#ifdef IPAD_RESIDENCY_AUDIT
    if (slice)
        residency::record(gpu ? residency::resident : residency::missed, mesh.strip.size(),
                          gpu ? 0 : mesh.count * mesh.stride, !gpuIndices);
#endif
    if (gpuIndices) indexData = reinterpret_cast<const void*>(uintptr_t(slice->indexOffset));
    // GL captures the buffer name at glVertexAttribPointer time.
    static GLuint lastArray{};
    if (lastArray != (gpu ? slice->vertexBuffer : 0)) client = {};
    lastArray = gpu ? slice->vertexBuffer : 0;
#else
#ifdef IPAD_STREAM_COMPARE
    stream_probe::observe(v, mesh, layers);
    const auto address = stream_probe::bind(mesh);
#else
    glstate::bindBuffer(GL_ARRAY_BUFFER, 0);
    const auto address = reinterpret_cast<uintptr_t>(mesh.bytes.data());
#endif
    glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
#endif
    glstate::attribute(0, true);
    glstate::attribute(1, true);
#ifdef IPAD_LAYER_UV16
    const bool packed = gpu && slice->fixedUV;
    const unsigned stride = packed ? mesh.uv + (mesh.stride - mesh.uv) / 2 : mesh.stride;
    const GLenum uvType = packed ? GL_SHORT : GL_FLOAT;
    const unsigned uvStep = packed ? 4 : 8;
#else
    const unsigned stride = mesh.stride;
    constexpr GLenum uvType = GL_FLOAT;
    constexpr unsigned uvStep = 8;
#endif
    // UV slots below may change independently (reflection or constant).
    const bool layoutChanged = client.update(address, mesh);
#ifdef IPAD_LAYER_CPU_COMPARE
    ++gles::layer_cpu::counts.draws;
    gles::layer_cpu::counts.sameLayout += !layoutChanged;
#endif
    if (layoutChanged) {
        IPAD_LAYER_CALL(pointers);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(address));
        IPAD_LAYER_CALL(pointers);
        glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, reinterpret_cast<const void*>(address + mesh.colour));
    }
    // Visit the currently active end first. Sampler indices and the shader's
    // compositing order are unchanged. resolve_wrap already unified aliases.
#ifdef IPAD_BATCH_MERGE_ONLY
    constexpr bool reverse = false;
#else
    const auto& unit = glstate::cache.unit;
    const bool reverse = state_batch::enabled && unit.known && unit.value != GL_TEXTURE0;
#endif
#ifdef IPAD_RASTER_TEST
    unsigned pinned=0;
#endif
    for (unsigned slot = 0; slot < layers.size(); ++slot) {
        const unsigned i = reverse ? unsigned(layers.size()) - 1 - slot : slot;
        const auto& surface = layers[i].surface;
        const auto& image = *reinterpret_cast<const gles::Image*>(surface.texture);
        const auto& bound = glstate::cache.textures[i];
        // Wrap belongs to the image and may have changed through another unit.
        // For NPOT repeat requests conservatively let bind_image resolve it.
#ifdef IPAD_RASTER_TEST
        if (raster_test::test==raster_test::audit && raster_test::variant)
            raster_test::request(image.texture);
        const unsigned selected=raster_test::pool()?bind_resident(surface,pinned):i;
        pinned|=1u<<selected;
        if (p.selected[i]!=selected) {
            glUniform1i(p.sampler[i],selected);
            p.selected[i]=selected;
            ++raster_test::counts.samplers;
        }
        if (raster_test::pool()) {
            // bind_resident already prepared this layer.
        } else if (raster_test::placeholder()) {
            const auto name=raster_test::shared() ? raster_test::commonName : image.rasterCopy;
            if (!name || !bound.known || bound.value!=name || image.dirty || !image.texture) {
                glstate::activeTexture(GL_TEXTURE0+i);
                bind_image(surface);
            }
        } else
#endif
        if (!pendingUnits || !glstate::enabled || !bound.known || !image.texture ||
            image.dirty || bound.value != image.texture ||
            image.wrapS != (surface.repeatU ? GL_REPEAT : GL_CLAMP_TO_EDGE) ||
            image.wrapT != (surface.repeatV ? GL_REPEAT : GL_CLAMP_TO_EDGE)) {
            glstate::activeTexture(GL_TEXTURE0 + i);
            bind_image(surface);
        }
#ifdef IPAD_LAYER_UV16
        auto warp = layers[i].transform;
        if (packed && !layers[i].reflection && !layers[i].zeroUv) {
            warp[0] /= uvScale;
            warp[1] /= uvScale;
        }
#else
        const auto& warp = layers[i].transform;
#endif
        if (p.lastWarp[i].needs(warp, Kind::layer))
            glUniform4fv(p.warp[i], 1, warp.data());
        if (p.lastTint[i].needs(layers[i].surface.tint, Kind::layer))
            glUniform4fv(p.tint[i], 1, layers[i].surface.tint.data());
        if (p.bounds[i] >= 0) {
            const auto& d = reinterpret_cast<const gles::Image*>(layers[i].surface.texture)->desc;
            const float u = layers[i].clampU ? .5f / d.width : -65504.f;
            const float v = layers[i].clampV ? .5f / d.height : -65504.f;
            if (p.lastBounds[i].needs({u, v, 1.f - u, 1.f - v}, Kind::layer))
                glUniform4f(p.bounds[i], u, v, 1.f - u, 1.f - v);
        }
        if (layers[i].zeroUv) {
            glstate::attribute(2 + i, false);
            glVertexAttrib2f(2 + i, 0, 0);
            continue;
        }
        glstate::attribute(2 + i, true);
        const bool env = layers[i].reflection;
        IPAD_LAYER_CALL(pointers);
        glVertexAttribPointer(2 + i, env ? 3 : 2, env ? GL_FLOAT : uvType, GL_FALSE, stride,
                              reinterpret_cast<const void*>(address + (env ? 12 : mesh.uv + uvStep * i)));
    }
    {
#ifdef IPAD_STATE_BATCH_COMPARE
        ++state_batch::counts.draws;
#endif
#ifdef IPAD_RASTER_TEST
        island::matprobe::record(mesh.strip.size(),layers.size(),p.cutoff>=0);
        raster_test::record(mesh.strip.size(),layers.size());
#endif
        WORLD_SCOPE(drawLayer);
#ifdef IPAD_WALK_GROUP
        const bool offset=base.bias && island::walk_cache::probe!=island::walk_cache::noOffset;
        if(offset){
            glstate::capability(GL_POLYGON_OFFSET_FILL,true);
            glPolygonOffset(0,-float(base.bias));
        }
#endif
        glDrawElements(GL_TRIANGLE_STRIP, mesh.strip.size(), GL_UNSIGNED_SHORT, indexData);
#ifdef IPAD_WALK_GROUP
        if(offset)glstate::capability(GL_POLYGON_OFFSET_FILL,false);
#endif
        ++stats.issued;
    }
    pendingUnits = layers.size();
    pendingBlend = base.blend;
#ifdef IPAD_LAYER_COMPARE
    if (!layer_probe::enabled) finish_layers();
#endif
    return true;
}
} // namespace
} // namespace render::mobile
