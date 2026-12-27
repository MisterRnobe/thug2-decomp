#ifdef IPAD_GAME_LOD
#include <SDL3/SDL_log.h>
#endif
#ifdef IPAD_FACADES
#include "transform.h"
#endif
#ifdef IPAD_SECTORS
#include "render_mobile/sectors.h"
#endif
#ifdef IPAD_WORLD_ATLAS
#include <SDL3/SDL.h>
#include "world_atlas_store.h"
#endif
#include "render_mobile/geometry_cpu.h"
#ifdef IPAD_WALK_GROUP
#include "platform/walk_cache.h"
#endif
#ifdef IPAD_GEOMETRY_PROBE
#include "render_mobile/geometry_probe.h"
#endif
#include "atlas_probe.h"
#include "residency_probe.h"
#include "bake_probe.h"
#include "platform/ipad_algorithm_audit.h"
#include "render_mobile/gles/world_probe.h"
// The only bridge from PC scene records and the existing GLES resource
// handles to the portable geometry compiler.
#include "world_backend.h"
#ifdef IPAD_BO_WORLD
#include "boston_store.h"
#endif
#ifdef IPAD_TEXTURE_PRELOAD
#include "render_mobile/dxt_neon.h"
#include "texture_probe.h"
#include "state_commands.h"
#endif
#if defined(IPAD_PREWARM) || defined(IPAD_TEXTURE_PRELOAD)
#include "render_pc/scene_render.h"
#include "render_pc/mesh_list.h"
#endif
#ifdef IPAD_JUMP_TRACE
#include <SDL3/SDL.h>
#include <unordered_set>
#endif
#include "layers.h"
#include "compiled_material.h"
#include "stream_probe.h"
#include "batch_probe.h"
#ifdef THUG2_STATIC_STRIPS
#include "render_mobile/static_strip.h"
#endif
#ifdef IPAD_BATCH_COMPARE
#include "render_mobile/strip_batch.h"
#endif
#include "render_mobile/skin_neon.h"
#include "render_mobile/compact_skin.h"
#include "render_pc/geom.h"
#include "gles_state.h"
#ifdef IPAD_GPU_SKIN
#include "gpu_skin_cache.h"
#endif
#include "render_mobile/scene.h"
#include "render_mobile/world.h"
#include "render_pc/bitmap_texture.h"
#include "render_pc/sub_mesh.h"
#include "render_pc/outline_draw.h"
#include "engine/gfx/rt_vertex_attributes.h"
#include "engine/gfx/engine_parts.h"
#include "engine/gfx/occlusion.h"
#include "engine/gfx/renderer.h"
#include "engine/gfx/surface_material.h"
#include "render_pc/render_state.h"
#ifdef IPAD_BAKED_LAYERS
#include "baked_store.h"
#endif

#ifdef IPAD_FACADES
#include "state_commands.h"
namespace render::gles { GLuint compile_shader(GLenum,const char*); }
#endif
namespace render::mobile {
namespace {
Scene& scene()
{
    static Scene instance(world_backend());
    return instance;
}
#ifdef IPAD_ALGORITHM_AUDIT
// Only adjacent successful strips within the same uninterrupted run.
// Equal state is a necessary condition, not proof that a merge is legal.
struct StripAudit {
    Layers previous{};
    View camera{};
    unsigned size{}, stride{}, colour{}, uv{};
    void note(const MeshView& mesh, const View& view, std::span<const Layer> passes)
    {
        auto& c = ipad_audit::current;
        ++c[ipad_audit::strips];
        c[ipad_audit::layered] += passes.size() > 1;
        if (size && previous[0].surface.texture == passes[0].surface.texture) {
            ++c[ipad_audit::sameTexture];
            if (size == passes.size() && std::equal(passes.begin(), passes.end(), previous.begin())) {
                ++c[ipad_audit::sameMaterial];
                if (stride == mesh.stride && colour == mesh.colour && uv == mesh.uv) {
                    ++c[ipad_audit::sameLayout];
                    if (camera.world == view.world && camera.view == view.view && camera.projection == view.projection &&
                        camera.inverted == view.inverted && camera.x == view.x && camera.y == view.y &&
                        camera.width == view.width && camera.height == view.height)
                        ++c[ipad_audit::sameView];
                }
            }
        }
        size = passes.size();
        std::copy(passes.begin(), passes.end(), previous.begin());
        camera = view;
        stride = mesh.stride;
        colour = mesh.colour;
        uv = mesh.uv;
    }
} stripAudit;
#endif
View view{};
} // namespace
#ifdef IPAD_SECTORS
void sectors::append(Group& g,const Scene::Entry& e,unsigned i)
{
    auto indices=scene().indices(e);
    g.members.push_back({i,e.source,unsigned(indices.size()/3)});
    g.indices.insert(g.indices.end(),indices.begin(),indices.end());
}
bool sectors::valid(const MeshRef& mesh,const Source& s)
{
    if (mesh.vertex_buffer_count()!=1 || mesh.per_vertex_data() || mesh.per_vertex_bytes() ||
        mesh.unknown98!=-1 || mesh.unknown48() || mesh.billboard() ||
        mesh.primitive_type()!=unsigned(GpuPrimitive::kTriangleStrip) ||
        mesh.fvf()!=s.format || mesh.stride()!=s.stride || mesh.vertex_count()!=s.count ||
        mesh.index_counts()[0]!=s.stripLength || beyond_clip_distance(&mesh)) return false;
    auto* vb=mesh.vertex_store(0);
    auto* ib=mesh.index_buffers()[0];
    return vb && ib && vb->buffer() && ib->buffer() && vb->arena_offset()==s.offset &&
           !vb->buffer()->locked && !ib->buffer()->locked &&
           vb->buffer()->revision==s.vertices && ib->buffer()->revision==s.indices;
}
#endif
#ifdef IPAD_BO_WORLD
boston::Binding boston::bind(const MeshRef& mesh)
{
    auto* mat=mesh.material();
    if(!mat || !mat->pass_count() || mat->pass_count()>4 || mat->texture_anim() || mat->depth_bias() ||
       mat->alpha_ref()>1 || (mat->blend_modes()[0]&kBlendModeMask) || (mesh.flags()&0x104) ||
       mesh.vertex_buffer_count()!=1 || mesh.per_vertex_data() || mesh.per_vertex_bytes() ||
       mesh.unknown98!=-1 || mesh.unknown48() || mesh.billboard() ||
       mesh.primitive_type()!=unsigned(GpuPrimitive::kTriangleStrip) || (mesh.fvf()&14)!=kFvfXyz)return {};
    auto* vb=mesh.vertex_store(0);
    auto* ib=mesh.index_buffers()[0];
    if(!vb||!ib||!vb->buffer()||!ib->buffer())return {};
    auto& vertices=*vb->buffer();
    auto& indices=*ib->buffer();
    const unsigned offset=vb->arena_offset(),count=mesh.index_counts()[0],stride=mesh.stride();
    auto attr=rt::vertex_attributes(mesh.fvf());
    if(vertices.locked||indices.locked||indices.format!=gpu_value::kFormatIndex16||
       offset>vertices.data.size()||count>indices.data.size()/2||stride<12||
       attr.colour>stride-4||attr.uv_sets<mat->pass_count()||stride<8*mat->pass_count()||
       attr.uv>stride-8*mat->pass_count()||mesh.vertex_count()>(vertices.data.size()-offset)/stride)return {};
    if(!store.attempted){
        store.attempted=true;
        if(!store.load(scene()))SDL_Log("Boston world unavailable");
    }
    MeshView v{std::span<const uint8_t>(vertices.data).subspan(offset),
               {reinterpret_cast<const uint16_t*>(indices.data.data()),count},mesh.vertex_count(),stride,attr.colour,attr.uv};
    auto it=store.records.find(bake::fingerprint(v,mat->checksum(),mat->pass_count()));
    if(it==store.records.end())return {};
    Binding b{it->second.entry,mat,2*it->second.entry.page+unsigned(bool(mat->two_sided())),
              mat->pass_count()>1,it->second.lod};
    b.entry.source={vertices.revision,indices.revision,offset,mesh.fvf(),v.count,count,stride};
    return b;
}
bool boston::draw(const MeshRef& mesh,const Binding& b)
{
    const auto& s=b.entry.source;
    if(mesh.material()!=b.material || mesh.vertex_buffer_count()!=1 || mesh.vertex_count()!=s.count ||
       mesh.fvf()!=s.format || mesh.stride()!=s.stride || mesh.index_counts()[0]!=s.stripLength ||
       (mesh.flags()&0x104) || beyond_clip_distance(&mesh))return false;
    auto* vb=mesh.vertex_store(0);
    auto* ib=mesh.index_buffers()[0];
    if(!vb||!ib||!vb->buffer()||!ib->buffer()||vb->arena_offset()!=s.offset||
       vb->buffer()->locked||ib->buffer()->locked||vb->buffer()->revision!=s.vertices||
       ib->buffer()->revision!=s.indices)return false;
    View view{};
    if(!scene().drawing()&&!current_view(view))return false;
    Material m{reinterpret_cast<uintptr_t>(store.image.get()),{1,1,1,1},false,false,bool(b.bucket&1),true};
    auto entry=b.entry;
    if(reduced && b.lod){
        entry.range.first+=entry.range.count;
        entry.range.count=b.lod;
    }
    if(!scene().enqueue(entry,m,view))return false;
    ++stats.submitted;
    ++counts.meshes;
    counts.triangles+=entry.range.count/3;
    counts.layered+=b.layered;
    return true;
}
#endif
void finish() { scene().finish(); }
#ifdef IPAD_WALK_GROUP
std::span<const uint16_t> walk_indices(const Scene::Entry& e){return scene().indices(e);}
#endif
void preload_geometry()
{
    scene().preload();
#ifdef IPAD_WORLD_ATLAS
    world_atlas::store.report();
#endif
#ifdef IPAD_BAKED_LAYERS
    bake::store.report();
#ifdef IPAD_ATLAS_PROBE
    SDL_Log("atlas_pages %u %u",unsigned(atlas::probe.small.pages.size()),unsigned(atlas::probe.large.pages.size()));
#endif
#endif
}
void reset()
{
    end_objects();
    clear_levels();
    scene().reset();
#ifdef IPAD_BO_WORLD
    boston::store={};
#endif
#ifdef IPAD_WORLD_ATLAS
    world_atlas::store = {};
#endif
#ifdef IPAD_BAKED_LAYERS
    bake::store = {};
#ifdef IPAD_ATLAS_PROBE
    atlas::probe = {};
#endif
#endif
}
#ifdef IPAD_PREPARED_MATERIAL
// Only retain the resolved pass state. No object is owned or dereferenced
// through the cache. Validate mutable inputs even when an address is reused.
struct PreparedMaterial {
    struct Pass {
        unsigned flags, blend, address;
        Layer layer;
    };
    Pass passes[4]{};
    unsigned count{};
    bool layered{}, late{};
    Material base{};

    bool apply(const MeshRef& mesh, bool isLate, Material& surface, Layers* extra) const
    {
        auto* mat = mesh.material();
        if (count != mat->pass_count() || layered != bool(extra) || late != isLate ||
            base.alphaRef != mat->alpha_ref() || base.twoSided != bool(mat->two_sided()))
            return false;
        for (unsigned i = 0; i < count; ++i) {
            const auto& p = passes[i];
            const auto* tex = mat->textures()[i];
            if (mat->pass_flags()[i] != p.flags || mat->blend_modes()[i] != p.blend ||
                mat->address_modes()[i] != p.address || !tex || !tex->texture || tex->render_target_ ||
                reinterpret_cast<uintptr_t>(tex->texture->image.get()) != p.layer.surface.texture)
                return false;
        }
        surface = base;
        surface.writeDepth = !(mesh.flags() & 0x100);
        surface.tint = mat->pass_color()[0];
        if (extra) {
            for (unsigned i = 0; i < count; ++i) {
                (*extra)[i] = passes[i].layer;
                (*extra)[i].surface.tint = mat->pass_color()[i];
                (*extra)[i].surface.writeDepth = surface.writeDepth;
            }
        }
        return true;
    }
};
static PreparedMaterial preparedMaterials[512];
#endif
static bool resolve_surface(const MeshRef& mesh, bool late, bool loading, Material& surface, Layers* extra)
{
    auto* mat = mesh.material();
    if (!mat || !mat->pass_count() || mat->pass_count() > 4)
        return false;
    if (!extra && (mat->pass_count() != 1 || (mat->pass_flags()[0] & (1 | 8))))
        return false;
#ifdef IPAD_PREPARED_MATERIAL
    // Keep animation, camera-dependent reflections and instance tints on
    // the original path. Identical images matter for resolve_wrap().
    auto& slot = preparedMaterials[(reinterpret_cast<uintptr_t>(mat) >> 4) % std::size(preparedMaterials)];
    bool cacheable = !mat->texture_anim() && (loading || (!(mesh.flags() & 4) && !renderer().instance_colour_on()));
    const bool hit = cacheable && slot.apply(mesh, late, surface, extra);
#ifdef IPAD_RESIDENCY_AUDIT
    if (residency::active) {
        ++residency::lookups;
        residency::hits += hit;
    }
#endif
    if (hit) return true;
#endif
    for (unsigned i = 0; i < mat->pass_count(); i++) {
        const unsigned flags = mat->pass_flags()[i];
#ifdef IPAD_PREPARED_MATERIAL
        if (flags & (1 | 2 | 8)) cacheable = false;
#endif
        if ((flags & 0x400) || ((flags & 1) && !mat->uv_wibble()[i]))
            return false;
        if (i && (mat->blend_modes()[i] & kBlendModeMask) > 13)
            return false;
    }
    if (!loading) {
        if (extra)
            mat->update_uv_wibbles();
        if (mat->pass_flags()[0] & 2)
            mat->update_color_anims();
        if (mat->texture_anim())
            mat->update_texture_anims();
    }
    const auto blend = mat->blend_modes()[0] & kBlendModeMask;
    Blend mode = Blend::Replace;
    if (blend != 0 && blend != kBlendModeVertexTexAlpha) {
        if (!late)
            return false;
        switch (blend) {
        case 1:
            mode = Blend::Add;
            break;
        case 3:
            mode = Blend::Subtract;
            break;
        case 4:
            mode = Blend::FixedSubtract;
            break;
        case kBlendModeFixBlend:
            mode = Blend::FixedAlpha;
            break;
        case kBlendModeBrighten:
            mode = Blend::Brighten;
            break;
        case kBlendModeAlpha:
            mode = Blend::Alpha;
            break;
        case kBlendModeModulate:
            mode = Blend::Modulate;
            break;
        case kBlendModeMultiplyColour:
            mode = Blend::Multiply;
            break;
        case kBlendModePrimitive:
            mode = Blend::Premultiplied;
            break;
        default:
            return false;
        }
    }
    for (unsigned pass = 0; pass < mat->pass_count(); ++pass) {
        auto* tex = mat->textures()[pass];
        if (!tex || !tex->texture || tex->render_target_)
            return false;
        const unsigned address = mat->address_modes()[pass];
        auto layer = Material{reinterpret_cast<uintptr_t>(tex->texture->image.get()),
                              mat->pass_color()[pass],
                              (address & 65535) == 0,
                              (address >> 16) == 0,
                              mat->two_sided() != 0,
                              (mat->pass_flags()[pass] & 0x1000) != 0,
                              mat->alpha_ref(),
                              mode,
                              (mesh.flags() & 0x100) == 0};
        if (mode == Blend::FixedAlpha || mode == Blend::FixedSubtract) {
            const unsigned alpha = mat->blend_modes()[0] >> 24;
            layer.factor = alpha >= 128 ? 255 : alpha * 2;
        }
        if (!loading && !(mat->pass_flags()[pass] & 0x80)) {
            for (unsigned i = 0; i < 3; ++i) {
                if (renderer().instance_colour_on())
                    layer.tint[i] *= renderer().instance_colour()[i] / 128.f;
                else if (mesh.flags() & 4)
                    layer.tint[i] *= 2.f * mesh.color()[i];
            }
        }
        if (!pass)
            surface = layer;
        if (extra) {
            auto& out = (*extra)[pass];
            out.surface = layer;
            out.mode = mat->blend_modes()[pass] & kBlendModeMask;
            if ((mat->pass_flags()[pass] & 8) && renderer().near_camera()) {
                const auto& scale = mat->reflection_tiling()[pass];
                out.reflection = true;
                out.transform = {scale[0] * .5f, scale[1] * .5f, .5f, .5f};
            } else if (mat->pass_flags()[pass] & 1) {
                auto* w = mat->uv_wibble()[pass];
                out.transform = {w->matrix()[0], w->matrix()[1], w->offset()[0], w->offset()[1]};
            }
        }
    }
    if (extra)
        resolve_wrap(std::span(*extra).first(mat->pass_count()));
#ifdef IPAD_PREPARED_MATERIAL
    if (cacheable) {
        slot.count = mat->pass_count();
        slot.layered = bool(extra);
        slot.late = late;
        slot.base = surface;
        for (unsigned i = 0; i < slot.count; ++i)
            slot.passes[i] = {mat->pass_flags()[i], mat->blend_modes()[i], mat->address_modes()[i],
                              extra ? (*extra)[i] : Layer{surface}};
    }
#endif
    return true;
}
static bool cached_surface(const MeshRef& mesh, bool late, bool loading, Material& surface, Layers* extra)
{
    WORLD_DETAIL(material);
#ifdef IPAD_COMPILED_MATERIAL
    auto* entry = compiled::current;
    auto* mat = mesh.material();
    const auto tick = gles::trace::tick;
    if (entry && tick && !loading && &mesh == compiled::currentMesh && mat && entry->material == mat &&
        !(mesh.flags() & 4) && !renderer().instance_colour_on()) {
        ++compiled::requests;
        const auto count = mat->pass_count();
        const bool near = renderer().near_camera();
        if (entry->tick == tick && entry->count == count && entry->layered == bool(extra) &&
            entry->late == late && entry->near == near) {
            ++compiled::hits;
            compiled::animatedHits += entry->animated;
            surface = entry->surface;
            surface.writeDepth = !(mesh.flags() & 0x100);
            if (extra) {
                for (unsigned i=0; i<count; ++i) {
                    (*extra)[i] = entry->layers[i];
                    (*extra)[i].surface.writeDepth = surface.writeDepth;
                }
            }
            // Replay only in the excluded warmup before each timed section.
            if (tick >= 300 && (tick-300)%240 < 60) {
                ++compiled::checks;
                Material original{};
                Layers layers{};
                if (!resolve_surface(mesh,late,false,original,extra ? &layers : nullptr) ||
                    original!=surface || (extra && *extra!=layers))
                    ++compiled::errors;
            }
            return true;
        }
        if (!resolve_surface(mesh,late,false,surface,extra)) return false;
        entry->tick = tick;
        entry->count = count;
        entry->layered = bool(extra);
        entry->near = near;
        entry->late = late;
        entry->surface = surface;
        entry->animated = bool(mat->texture_anim()) || (mat->pass_flags()[0] & 2);
        for (unsigned i=0; extra && i<count; ++i) {
            entry->layers[i] = (*extra)[i];
            entry->animated |= bool(mat->pass_flags()[i] & 1);
        }
        ++compiled::fills;
        compiled::animatedFills += entry->animated;
        return true;
    }
#endif
    return resolve_surface(mesh,late,loading,surface,extra);
}
static bool surface_for(const MeshRef& mesh, bool late, bool loading, Material& surface, Layers* extra = nullptr)
{
    if(!cached_surface(mesh,late,loading,surface,extra))return false;
#ifdef IPAD_WALK_GROUP
    auto* mat=mesh.material();
    if(mat && island::walk_cache::biasUnits){
        surface.bias=mat->depth_bias()*island::walk_cache::biasUnits;
        if(extra)for(unsigned i=0;i<mat->pass_count() && i<4;i++)(*extra)[i].surface.bias=surface.bias;
    }
#endif
    return true;
}
#ifdef IPAD_TEXTURE_PRELOAD
void preload_textures(SceneRef& scene)
{
    if (!SDL_GL_GetCurrentContext()) return;
    const auto start = SDL_GetTicksNS();
    gles::invalidate_draw_state();
    GLint unit{}, previous{};
    glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
    glstate::activeTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
    // Keep only the driver's copy. Avoid an additional decoded CPU cache.
    constexpr unsigned budget = 32 * 1024 * 1024;
    unsigned bytes = 0, uploaded = 0, skipped = 0;
    std::unordered_set<const gles::Image*> seen;
    gles::texture_probe::preloading = true;
    for (auto* mesh : scene.mesh_run()) {
        auto* mat = mesh->material();
        if (!mat || mat->pass_count() > 4) continue;
        for (unsigned pass = 0; pass < mat->pass_count(); ++pass) {
            auto* handle = mat->textures()[pass];
            if (!handle || handle->render_target_ || !handle->texture) continue;
            auto* image = handle->texture->image.get();
            if (!image || image->texture || image->levels.empty() || !seen.insert(image).second) continue;
            const auto& d = image->desc;
            const auto& base = image->levels.front();
            if (!dxt::supported(d.format) || !d.width || !d.height || base.locked || base.bytes.empty() ||
                base.gpu_modified || (d.usage & (gpu_value::kUsageDynamic | gpu_value::kUsageRenderTarget))) continue;
            if (d.width > (budget-bytes)/4/d.height) {
                ++skipped;
                continue;
            }
            gles::upload(*image);
            bytes += d.width*d.height*4;
            ++uploaded;
        }
    }
    gles::texture_probe::preloading = false;
    glstate::bindTexture(GL_TEXTURE_2D, previous);
    glstate::activeTexture(unit);
    SDL_Log("texpreload uploaded=%u bytes=%u skipped=%u ms=%.3f GL=%x",
            uploaded, bytes, skipped, (SDL_GetTicksNS()-start)*1e-6, glGetError());
}
#endif
#ifdef IPAD_PREWARM
void warm_materials(SceneRef& scene)
{
    View initial{};
    if (!SDL_GL_GetCurrentContext() || !current_view(initial)) return;
    const auto start = SDL_GetTicksNS();
    unsigned warmed = 0;
    std::unordered_set<const MaterialRef*> seen;
    for (auto* mesh : scene.mesh_run()) {
        auto* mat = mesh->material();
        if (!mat || !mat->pass_count() || !seen.insert(mat).second ||
            (mat->pass_count() == 1 && !(mat->pass_flags()[0] & (1 | 8)))) continue;
        Material surface{};
        Layers layers{};
        if (!surface_for(*mesh, true, true, surface, &layers)) continue;
        warmed += warm_layers(initial, std::span(layers).first(mat->pass_count()));
    }
    SDL_Log("shader_preload materials=%u programs=%u ms=%.3f GL=%x", unsigned(seen.size()), warmed,
            (SDL_GetTicksNS() - start) * 1e-6, glGetError());
}
#endif
#ifdef IPAD_BAKE_POTENTIAL_PROBE
bake::Record bake::inspect(const MeshRef& mesh, bool latePass)
{
    auto* mat = mesh.material();
    if (!mat || mat->pass_count() < 2) return {};
    if (latePass) return {late};
    if (mesh.vertex_buffer_count() != 1 || mesh.per_vertex_data() || mesh.per_vertex_bytes() ||
        mesh.unknown98 != -1 || mesh.unknown48() || mesh.billboard() ||
        mesh.primitive_type() != unsigned(GpuPrimitive::kTriangleStrip) || (mesh.fvf() & 14) != kFvfXyz)
        return {dynamic};
    if (mat->pass_count() > 4 || mat->depth_bias() || (mesh.flags() & 0x100)) return {state};
    if (mat->texture_anim()) return {animated};
    bool usesAlpha = false, previousVertex = false;
    for (unsigned i = 0; i < mat->pass_count(); ++i) {
        const auto flags = mat->pass_flags()[i];
        if (flags & (8 | 0x400)) return {reflection};
        if (flags & (1 | 2 | 0x800)) return {animated};
        const unsigned mode = mat->blend_modes()[i] & kBlendModeMask;
        // Modes 12/13 in layer_shader.h reuse the previous pass's alpha.
        if (!i || (mode != 12 && mode != 13)) previousVertex = !(flags & 0x1000);
        if (i && (mode == 1 || mode == 3 || mode == 5 || mode == 7 || mode == 9 ||
                  mode == 12 || mode == 13)) usesAlpha |= previousVertex;
        auto* tex = mat->textures()[i];
        if (!tex || !tex->texture || !tex->texture->image || tex->render_target_ ||
            (tex->texture->image->desc.usage & (gpu_value::kUsageDynamic | gpu_value::kUsageRenderTarget)))
            return {state};
    }
    Material base{};
    Layers layers{};
    if (!surface_for(mesh, false, true, base, &layers) || base.blend != Blend::Replace || !base.writeDepth)
        return {state};
    auto* vb = mesh.vertex_store(0);
    if (!vb || !vb->buffer() || vb->buffer()->locked || vb->arena_offset() > vb->buffer()->data.size())
        return {layout};
    const auto attr = rt::vertex_attributes(mesh.fvf());
    if (attr.uv_sets < mat->pass_count()) return {layout};
    const auto& d = mat->textures()[0]->texture->image->desc;
    MeshView v{std::span<const uint8_t>(vb->buffer()->data).subspan(vb->arena_offset()), {},
               mesh.vertex_count(), mesh.stride(), attr.colour, attr.uv};
    return {classify(v, mat->pass_count(), usesAlpha, d.width, d.height), mat};
}
#endif
#ifdef IPAD_GEOMETRY_PROBE
geometry_probe::Mesh geometry_probe::inspect(const MeshRef& mesh)
{
    auto* ib = mesh.index_buffers()[0];
    unsigned count = mesh.index_counts()[0];
    if (!ib || !ib->buffer() || ib->buffer()->locked || ib->buffer()->format != gpu_value::kFormatIndex16 ||
        count > ib->buffer()->data.size()/2 || mesh.primitive_type() != unsigned(GpuPrimitive::kTriangleStrip))
        return {};
    auto result = topology({reinterpret_cast<const uint16_t*>(ib->buffer()->data.data()),count},mesh.vertex_count());
    auto* mat = mesh.material();
    result.fixed = mesh.vertex_buffer_count() == 1 && !mesh.per_vertex_data() && !mesh.per_vertex_bytes() &&
        !mesh.billboard() && !mesh.unknown48() && !(mesh.flags() & 0x100) && mat && mat->pass_count() &&
        !mat->depth_bias() && !(mat->blend_modes()[0] & kBlendModeMask) && !mat->texture_anim();
    return result;
}
#endif
#ifdef IPAD_ISOLATE
// Only valid while the simulation is held. Different instances can share
// a mesh, so each pass and draw has its own pose and resolved material.
struct Frozen {
    const MeshRef* mesh{};
    bool world{};
    unsigned pass{}, count{}, buffer{}, bones{};
    enum Kind { fallback, page, layer, strip, skin } kind{};
    Scene::Entry entry{};
    Material surface{};
    Layers planes{};
    const StaticSlice* slice{};
    MeshView v{};
    std::vector<uint8_t> data;
    std::vector<uint16_t> indices;
    std::vector<float> rows;
    void copy(const MeshView& input) {
        v=input;
        const auto src=input.bytes.first(input.count*input.stride);
        data.assign(src.begin(),src.end());
        indices.assign(input.strip.begin(),input.strip.end());
        v.bytes=data;
        v.strip=indices;
    }
};
static std::vector<Frozen> packets;
static unsigned passNumber, cursor;
static Frozen* building;
#endif
static bool process(const MeshRef& mesh, uintptr_t* key, bool late, const Scene::Entry** prepared,
                    [[maybe_unused]] bool proxy = false)
{
    WORLD_DETAIL(geometry);
    if (mesh.vertex_buffer_count() != 1 || mesh.per_vertex_data() || mesh.per_vertex_bytes() || mesh.unknown98 != -1 ||
        mesh.unknown48() || mesh.billboard() || (!late && (mesh.flags() & 0x100)) ||
        mesh.primitive_type() != unsigned(GpuPrimitive::kTriangleStrip) || (mesh.fvf() & 14) != kFvfXyz ||
        (!key && (outline_draw::flat_on() || renderer().submit_locked() || renderer().instance_colour_on() ||
                  engine_parts().suppress_draw() || beyond_clip_distance(&mesh))))
        return false;
    Material surface{};
#ifdef IPAD_BAKE_PROXY
    Layers layers{};
    if (proxy) {
        if (late || (!key && !renderer().z_write()) ||
            !surface_for(mesh, false, key != nullptr, surface, &layers) ||
            surface.blend != Blend::Replace || !surface.writeDepth) return false;
#ifdef IPAD_BAKED_LAYERS
        if (!key && !bake::store.apply(&mesh,layers,surface)) return false;
#endif
    } else
#endif
#if defined(IPAD_GROUP_OPAQUE) && defined(THUG2_RESIDENT_STRIPS)
    // Only classify static opaque strips during level preparation. The actual
    // draw still resolves animated textures, UV transforms and state per mesh.
    const auto* groupMat = key ? mesh.material() : nullptr;
    const bool groupStrip = key && !late && groupMat && groupMat->pass_count() &&
        (groupMat->pass_count() > 1 || (groupMat->pass_flags()[0] & (1 | 8)));
    if (groupStrip) {
        Layers groupLayers{};
        if (!surface_for(mesh, false, true, surface, &groupLayers))
            return false;
    } else
#endif
    if (!surface_for(mesh, late, key != nullptr, surface))
        return false;
    auto* vb = mesh.vertex_store(0);
    auto* ib = mesh.index_buffers()[0];
    if (!vb || !ib || !vb->buffer() || !ib->buffer())
        return false;
    auto& vertices = *vb->buffer();
    auto& indices = *ib->buffer();
    const auto offset = vb->arena_offset();
    const unsigned count = mesh.index_counts()[0];
    if (vertices.locked || indices.locked || offset > vertices.data.size() ||
        indices.format != gpu_value::kFormatIndex16 || count > indices.data.size() / 2)
        return false;
    const Source source{vertices.revision, indices.revision, offset, mesh.fvf(), mesh.vertex_count(), count,
                        mesh.stride()};
#ifdef IPAD_BAKE_PROXY
    if (proxy && !key && (!*prepared || (*prepared)->source != source)) return false;
#endif
    if (!key && *prepared && (*prepared)->source == source) {
        if (!scene().drawing() && !current_view(view))
            return false;
        finish_layers();
#ifdef IPAD_WORLD_ATLAS
        if (!late && !proxy) {
            const auto& selected = world_atlas::store.select(**prepared,surface);
            return scene().enqueue(selected,surface,view);
        }
#endif
        const bool ok=scene().enqueue(**prepared, surface, view);
#ifdef IPAD_ISOLATE
        if (ok && building && building->mesh==&mesh) {
            building->kind=Frozen::page;
            building->entry=**prepared;
            building->surface=surface;
        }
#endif
        return ok;
    }
    const auto attr = rt::vertex_attributes(mesh.fvf());
    if (attr.colour == rt::kNoAttribute || attr.uv == rt::kNoAttribute)
        return false;
    if (!key && !scene().drawing() && !current_view(view))
        return false;
#if defined(IPAD_GROUP_OPAQUE) && defined(THUG2_RESIDENT_STRIPS)
    if (groupStrip) {
        const auto stride = mesh.stride();
        if (groupMat->depth_bias() || (groupMat->blend_modes()[0] & kBlendModeMask) ||
            stride < 12 || attr.colour > stride - 4 || attr.uv_sets < groupMat->pass_count() ||
            attr.uv + 8u * groupMat->pass_count() > stride || count < 3 || !mesh.vertex_count() ||
            mesh.vertex_count() > (vertices.data.size() - offset) / stride)
            return false;
        for (unsigned i = 0; i < groupMat->pass_count(); ++i)
            if (groupMat->pass_flags()[i] & 8) return false;
        *key = reinterpret_cast<uintptr_t>(groupMat);
        return true;
    }
#endif
    MeshView input{std::span<const uint8_t>(vertices.data).subspan(offset),
                         {reinterpret_cast<const uint16_t*>(indices.data.data()), count},
                         mesh.vertex_count(),
                         mesh.stride(),
                         attr.colour,
                         attr.uv};
    if (key) {
        // Bias always remains an ordering boundary.
        *key = proxy || mesh.material()->depth_bias() || mesh.material()->texture_anim() ? 0 : surface.texture;
#if defined(IPAD_GROUP_OPAQUE) && defined(THUG2_RESIDENT_STRIPS)
        if (!late && !groupMat->depth_bias() && groupMat->texture_anim() &&
            !(groupMat->blend_modes()[0] & kBlendModeMask))
            *key = reinterpret_cast<uintptr_t>(groupMat);
#endif
        auto id = reinterpret_cast<uintptr_t>(&mesh);
#ifdef IPAD_BAKED_LAYERS
        std::vector<uint8_t> scratch;
        if (proxy) {
            if (!bake::store.prepare(&mesh,mesh.material()->checksum(),mesh.material()->pass_count(),
                                     layers,input,scratch)) return false;
            id |= 1; // Never reuse remapped UVs for a regular submission.
        }
#endif
        if (!scene().prepare(id, source, input, prepared)) return false;
#ifdef IPAD_WORLD_ATLAS
        if (!late && !proxy && *key && prepared && surface.blend==Blend::Replace && surface.writeDepth)
            world_atlas::store.prepare(scene(),*prepared,input,surface,mesh.material()->textures()[0]->texture->image);
#endif
        return true;
    }
#ifdef IPAD_ALGORITHM_AUDIT
    stripAudit.size = 0;
#endif
    finish_layers();
    return scene().submit(reinterpret_cast<uintptr_t>(&mesh), source, input, surface, view);
}
#ifdef IPAD_BAKE_PROXY
bool proxy_layer(const MeshRef& mesh, bool loading, const Scene::Entry** entry)
{
    uintptr_t key{};
    return process(mesh, loading ? &key : nullptr, false, entry, true);
}
#endif
uintptr_t prepare(const MeshRef& mesh, bool late, const Scene::Entry** entry)
{
    uintptr_t key{};
    return process(mesh, &key, late, entry) ? key : 0;
}
#ifdef IPAD_FACADES
#include "arch_flat.inl"
#endif
bool submit(const MeshRef& mesh, bool late, const Scene::Entry* entry)
{
    ++stats.submitted;
#ifdef IPAD_GEOMETRY_CPU_COMPARE
    ++geometry_cpu::counts.submitted;
#endif
    // Unprepared animated/layered strips cannot pass resolve_surface without
    // extra layers. Go straight to draw_object, checking the live material
    // because scripts can replace it after the level was prepared.
    if (geometry_cpu::enabled && !entry) {
        const auto* mat = mesh.material();
        if (mat && mat->pass_count() && (mat->pass_count() > 1 || (mat->pass_flags()[0] & (1 | 8)))) {
#ifdef IPAD_GEOMETRY_CPU_COMPARE
            ++geometry_cpu::counts.bypassed;
#endif
            return false;
        }
    }
    return process(mesh, nullptr, late, &entry);
}

namespace {
bool objectsActive{};
#ifdef IPAD_BATCH_COMPARE
StripBatch pending;
void flush_strips()
{
    if (!pending.empty()) {
        draw_strip(pending.mesh(), pending.material());
        pending.clear();
    }
}
#endif
std::vector<Vertex> pose;
std::vector<LayerVertex> layeredPose;

template <class Output>
bool pose_mesh(const MeshRef& mesh, MeshView& v, std::vector<Output>& buffer)
{
    WORLD_SCOPE(skin);
    buffer.resize(v.count);
    const auto palette = bone_palette();
    const auto n = mesh.bone_influences();
#ifdef IPAD_COMPACT_SKIN
    const auto sets = mesh.unknowna4();
    const auto* data = mesh.per_vertex_data();
    const std::span<const uint8_t> bytes{data, v.count * compact_skin::stride(sets)};
    auto packed = [&](std::span<Output> dest) {
        using Matrix = typename decltype(palette)::element_type;
        auto transform = [&]<class Source>() {
            return optimizeObjects ? skin_neon<Matrix, Output, Source>(bytes, n, palette, dest)
                                   : skin<Matrix, Output, Source>(bytes, n, palette, dest);
        };
        if constexpr (sizeof(Output) == sizeof(Vertex)) {
            if (sets == 1)
                return transform.template operator()<compact_skin::Record<2>>();
        }
        return transform.template operator()<compact_skin::Record<8>>();
    };
#ifdef IPAD_SKIN_COMPARE
    const std::span<const uint8_t> original{data + compact_skin::size(v.count, sets), v.count * sizeof(SkinSource)};
    auto baseline = [&](std::span<Output> dest) { return skin_neon(original, n, palette, dest); };
    auto& c = compact_skin::counts;
    const auto start = SDL_GetTicksNS();
    const bool ok = compact_skin::enabled ? packed(buffer) : baseline(buffer);
    c.nanos += SDL_GetTicksNS() - start;
    c.vertices += v.count;
    if (sets == 1) c.single += v.count;
    if (compact_skin::enabled) c.compact += v.count;
    if (compact_skin::verify) {
        static std::vector<Output> other;
        other.resize(v.count);
        const bool valid = compact_skin::enabled ? baseline(other) : packed(other);
        if (valid != ok || (ok && std::memcmp(buffer.data(), other.data(), v.count*sizeof(Output)))) ++c.errors;
        if (ok && valid) c.checked += v.count;
    }
    if (!ok) return false;
#else
    if (!packed(buffer)) return false;
#endif
#else
    const std::span<const uint8_t> bytes{mesh.per_vertex_data(), v.count * sizeof(SkinSource)};
    if (!(optimizeObjects ? skin_neon(bytes, n, palette, std::span(buffer))
                          : skin(bytes, n, palette, std::span(buffer))))
        return false;
#endif
    v.bytes = {reinterpret_cast<const uint8_t*>(buffer.data()), buffer.size() * sizeof(Output)};
    v.stride = sizeof(Output);
    v.colour = offsetof(Output, bgra);
    v.uv = offsetof(Output, uv);
    return true;
}
} // namespace
void end_objects(bool keepLayers)
{
#ifdef IPAD_ALGORITHM_AUDIT
    if (!keepLayers || objectsActive) stripAudit.size = 0;
#endif
    if (!keepLayers) finish_layers();
#ifdef IPAD_BATCH_COMPARE
    flush_strips();
#endif
    if (objectsActive)
        world_backend().end();
    objectsActive = false;
}
#ifdef IPAD_ISOLATE
void packet_frame(bool first) {
    if (first) packets.clear();
    passNumber=cursor=0;
    building=nullptr;
}
void packet_pass() { ++passNumber; }
bool packet_draw(const MeshRef& mesh,bool world) {
    building=nullptr;
    if (cursor==packets.size()) {
        building=&packets.emplace_back();
        building->mesh=&mesh;
        building->pass=passNumber;
        building->world=world;
        ++cursor;
        ++island::misses;
        return false;
    }
    const auto& p=packets[cursor++];
    if (p.mesh!=&mesh || p.pass!=passNumber || p.world!=world || p.kind==Frozen::fallback) {
        ++island::misses;
        return false;
    }
    if (p.kind==Frozen::page) {
        if (!scene().drawing() && !current_view(view)) return false;
        finish_layers();
        if (!scene().enqueue(p.entry,p.surface,view)) return false;
        ++stats.submitted;
    } else {
        if (world) finish();
        if (p.kind==Frozen::layer) {
            end_objects(true);
            if (!current_view(view) || !draw_layers(view,p.v,std::span(p.planes).first(p.count),false,p.slice))
                return false;
            ++stats.layered;
            ++island::layers;
        } else {
            finish_layers();
            if (!objectsActive) {
                if (!current_view(view) || !world_backend().begin(view)) return false;
                objectsActive=true;
            }
            if (p.kind==Frozen::skin) {
                if (!draw_skin(p.v,p.surface,p.buffer,p.rows.data(),p.bones)) return false;
                ++island::skins;
                ++stats.directSkin;
            } else draw_strip(p.v,p.surface);
        }
        renderer().count_draw(p.v.strip.size()-2);
        ++stats.direct;
        if (world) end_objects(true);
    }
    ++island::hits;
    return true;
}
void packet_end() {
    building=nullptr;
    if (cursor!=packets.size()) ++island::errors;
}
#endif
void trace_fallback(const MeshRef& mesh)
{
#ifdef IPAD_JUMP_TRACE
    static std::unordered_set<const MeshRef*> seen;
    const auto* m = mesh.material();
    if (enabled && m && seen.size() < 96 && seen.insert(&mesh).second)
        SDL_Log("reject fvf=%x n=%u flags=%x blend=%u tex=%d vb=%u lod=%d billboard=%d animated=%d count=%u locked=%d pass2=%x/%u/%d target=%d/%d near=%d colors=%u prim=%u bone=%d same=%d wrap=%x/%x stride=%u vertices=%u",
                mesh.fvf(), unsigned(m->pass_count()), unsigned(m->pass_flags()[0]),
                unsigned(m->blend_modes()[0] & kBlendModeMask), !!m->textures()[0], unsigned(mesh.vertex_buffer_count()),
                !!mesh.unknown48(), !!mesh.billboard(), !!mesh.per_vertex_bytes(), unsigned(mesh.index_counts()[0]),
                !!renderer().pixel_shader_locked(), unsigned(m->pass_flags()[1]), unsigned(m->blend_modes()[1] & kBlendModeMask),
                !!m->textures()[1], m->textures()[0] && m->textures()[0]->render_target_,
                m->pass_count() > 1 && m->textures()[1] && m->textures()[1]->render_target_,
                !!renderer().near_camera(), unsigned(m->anim_colour_run().size()),
                unsigned(mesh.primitive_type()), int(mesh.unknown98), m->textures()[0] == m->textures()[1],
                unsigned(m->address_modes()[0]), unsigned(m->address_modes()[1]), unsigned(mesh.stride()),
                unsigned(mesh.vertex_count()));
#endif
}
#ifdef THUG2_STATIC_STRIPS
void StaticStrips::build(std::span<MeshRef* const> list, std::span<const unsigned> order)
{
#ifdef THUG2_RESIDENT_STRIPS
    release();
#endif
    pages.clear();
    slices.assign(list.size(), {});
#ifdef IPAD_STRIP_NORMALS
    std::vector<uint8_t> scratch;
    size_t originalBytes = 0, packedBytes = 0;
#endif
    const MaterialRef* last = nullptr;
    for (size_t j = 0; j < order.size(); ++j) {
        unsigned i = order[j];
        const auto& mesh = *list[i];
        auto* mat = mesh.material();
        bool join = last && last == mat;
        last = nullptr;
#ifndef IPAD_SOLO_VBO
        if (!join && (j + 1 == order.size() || list[order[j + 1]]->material() != mat)) {
#ifdef IPAD_RESIDENCY_AUDIT
            slices[i].skippedSolo = true;
#endif
            continue;
        }
#endif
        if (!mat || !mat->pass_count() || mat->pass_count() > 4 ||
            (mat->pass_count() == 1 && !(mat->pass_flags()[0] & (1 | 8))) ||
            mesh.per_vertex_data() || mesh.per_vertex_bytes() || mesh.vertex_buffer_count() != 1 ||
            (mesh.fvf() & 14) != kFvfXyz || mesh.primitive_type() != unsigned(GpuPrimitive::kTriangleStrip))
            continue;
        auto* vb = mesh.vertex_store(0);
        auto* ib = mesh.index_buffers()[0];
        if (!vb || !ib || !vb->buffer() || !ib->buffer()) continue;
        auto& vertices = *vb->buffer();
        auto& indices = *ib->buffer();
        unsigned offset = vb->arena_offset(), count = mesh.index_counts()[0];
        if (vertices.locked || indices.locked || offset > vertices.data.size() || count < 3 ||
            indices.format != gpu_value::kFormatIndex16 || count > indices.data.size()/2) continue;
        auto attr = rt::vertex_attributes(mesh.fvf());
        MeshView v{std::span<const uint8_t>(vertices.data).subspan(offset),
                   {reinterpret_cast<const uint16_t*>(indices.data.data()), count},
                   mesh.vertex_count(), mesh.stride(), attr.colour, attr.uv};
        if (!indices.checked.valid(v.strip, v.count, indices.revision)) continue;
        const Source source{vertices.revision, indices.revision, offset, mesh.fvf(), mesh.vertex_count(),
                            count, mesh.stride()};
        // Bound the client array size even for very long runs.
#ifdef IPAD_STRIP_NORMALS
        // Preserve the original page boundaries for the comparison.
        if (join && size_t(pages.back().mesh().count) * slices[order[j-1]].source.stride >= 65536)
            join = false;
        bool needsNormal = false;
        for (unsigned pass = 0; pass < mat->pass_count(); ++pass)
            needsNormal |= (mat->pass_flags()[pass] & 8) != 0;
        if (attr.normal == 12 && !needsNormal) omit_normal(v, scratch);
#else
        if (join && pages.back().mesh().bytes.size() >= 65536) join = false;
#endif
        if (!add(i, v, source, !join) && !(join && add(i, v, source, true))) continue;
#ifdef IPAD_STRIP_NORMALS
        originalBytes += v.count * mesh.stride();
        packedBytes += v.count * v.stride;
#endif
        last = mat;
#ifdef IPAD_BATCH_COMPARE
        ++batch_probe::built;
        batch_probe::storage += v.count * v.stride + count * sizeof(uint16_t);
#endif
    }
#ifdef THUG2_RESIDENT_STRIPS
    upload();
#if defined(IPAD_STRIP_NORMALS) && defined(IPAD_JUMP_TRACE)
    if (originalBytes) SDL_Log("strip_normals bytes=%zu/%zu", packedBytes, originalBytes);
#endif
#endif
}
#endif
bool draw_object(const MeshRef& mesh, const MeshRef* next, [[maybe_unused]] const StaticSlice* slice, [[maybe_unused]] bool simplify)
{
    WORLD_DETAIL(object);
    if (mesh.unknown98 != -1 || mesh.unknown48() || mesh.billboard() ||
        mesh.primitive_type() != unsigned(GpuPrimitive::kTriangleStrip) || !mesh.vertex_count() ||
        renderer().submit_locked() || renderer().pixel_shader_locked() || outline_draw::flat_on() ||
        engine_parts().suppress_draw() || beyond_clip_distance(&mesh))
        return false;
    auto* ib = mesh.index_buffers()[0];
    const unsigned count = mesh.index_counts()[0];
    if (!ib || !ib->buffer() || count < 3)
        return false;
    auto& indices = *ib->buffer();
    if (indices.locked || indices.format != gpu_value::kFormatIndex16 || count > indices.data.size() / 2)
        return false;
    auto* mat = mesh.material();
    if (!mat || !mat->pass_count())
        return false;
    const bool layered = mat->pass_count() > 1 || (mat->pass_flags()[0] & (1 | 8));
    Layers layers{};
    Material m{};
    if (!surface_for(mesh, true, false, m, layered ? &layers : nullptr))
        return false;
    MeshView v{};
    v.strip = {reinterpret_cast<const uint16_t*>(indices.data.data()), count};
    v.count = mesh.vertex_count();
    if (!indices.checked.valid(v.strip, v.count, indices.revision))
        return false;
    if (mesh.per_vertex_data()) {
        if (mesh.per_vertex_bytes())
            return false;
        for (unsigned i = 0; i < mat->pass_count(); ++i)
            if (layers[i].reflection)
                return false;
        if (mesh.unknowna4() < mat->pass_count() || mesh.unknowna4() > 4)
            return false;
#ifdef IPAD_GPU_SKIN
        if (!layered) {
#ifdef IPAD_CITY_ROUTE
            gpu_skin::observe();
#endif
            v.stride = compact_skin::stride(mesh.unknowna4());
            v.bytes = {mesh.per_vertex_data(), v.count * v.stride};
            v.colour = 12;
            v.uv = 16;
            finish_layers();
            if (!objectsActive) {
                if (!current_view(view) || !world_backend().begin(view)) return false;
                objectsActive = true;
            }
            float rows[480];
            gpu_skin::Entry* entry;
            {
                WORLD_SCOPE(skin);
                entry = gpu_skin::prepare(v, mesh.bone_influences(),
                    compact_skin::version(v.bytes.data(), v.count, mesh.unknowna4()));
                if (entry && !entry->palette.rows(bone_palette(), rows)) entry = nullptr;
            }
            if (entry) {
                Material resolved = m;
                resolved.writeDepth = m.writeDepth && renderer().z_write();
                if (draw_skin(v, resolved, entry->buffer, rows, entry->palette.count)) {
#ifdef IPAD_ISOLATE
                    if (building && building->mesh==&mesh) {
                        building->copy(v);
                        building->surface=resolved;
                        building->buffer=entry->buffer;
                        building->bones=entry->palette.count;
                        building->rows.assign(rows,rows+building->bones*12);
                        building->kind=Frozen::skin;
                    }
#endif
#ifdef IPAD_CITY_ROUTE
                    ++gpu_skin::draws;
                    gpu_skin::vertices += v.count;
#endif
                    renderer().count_draw(count - 2);
                    ++stats.direct;
                    ++stats.directSkin;
                    return true;
                }
            }
        }
#endif
        if (!(mat->pass_count() > 1 ? pose_mesh(mesh, v, layeredPose) : pose_mesh(mesh, v, pose)))
            return false;
    } else {
        if (mesh.vertex_buffer_count() != 1 || (mesh.fvf() & 14) != kFvfXyz)
            return false;
        auto* vb = mesh.vertex_store(0);
        if (!vb || !vb->buffer() || vb->buffer()->locked || vb->arena_offset() > vb->buffer()->data.size())
            return false;
        v.bytes = std::span<const uint8_t>(vb->buffer()->data).subspan(vb->arena_offset());
        auto attr = rt::vertex_attributes(mesh.fvf());
        unsigned needed = 0;
        for (unsigned i = 0; i < mat->pass_count(); ++i) {
            if (layers[i].reflection) {
                if (attr.normal != 12)
                    return false;
            } else if (i >= attr.uv_sets && (mat->pass_flags()[i] & 8)) {
                // Reflection generation is disabled at distance. Missing UVs default to zero.
                layers[i].zeroUv = true;
            } else
                needed = i + 1;
        }
        if (attr.uv_sets < needed)
            return false;
        v.stride = mesh.stride();
        v.colour = attr.colour;
        v.uv = attr.uv;
        if (v.stride < 12 || v.colour > v.stride - 4 || (needed && v.uv > v.stride - 8) ||
            v.count > v.bytes.size() / v.stride)
            return false;
        if (const auto* animation = mesh.per_vertex_bytes(); animation && !mat->anim_colour_run().empty()) {
            // Patch a temporary stream. Unanimated vertices keep their original colour.
            static std::vector<uint8_t> tinted;
            const auto colours = mat->anim_colour_run();
            tinted.resize(v.count * v.stride);
            std::memcpy(tinted.data(), v.bytes.data(), tinted.size());
            for (unsigned i = 0; i < v.count; ++i) {
                const unsigned index = animation[i];
                if (index > colours.size())
                    return false;
                if (index)
                    std::memcpy(tinted.data() + i * v.stride + v.colour, &colours[index - 1], sizeof(uint32_t));
            }
            v.bytes = tinted;
        }
    }
    m.writeDepth = m.writeDepth && renderer().z_write();
#ifdef IPAD_STREAM_COMPARE
    stream_probe::skinned = mesh.per_vertex_data() != nullptr;
#endif
#ifdef IPAD_RESIDENCY_AUDIT
    const auto* originalSlice = slice;
    const bool staticWorld = originalSlice && !mesh.per_vertex_data() && !mesh.per_vertex_bytes();
#endif
    if (layered) {
        end_objects(true);
        layers[0].surface.writeDepth = m.writeDepth;
        bool mayJoin = false;
#ifdef THUG2_STATIC_STRIPS
        if (slice && slice->page && !mesh.per_vertex_data() && !mesh.per_vertex_bytes()) {
            auto* vb = mesh.vertex_store(0);
            const Source live{vb->buffer()->revision, indices.revision, vb->arena_offset(), mesh.fvf(),
                              mesh.vertex_count(), count, mesh.stride()};
            if (live != slice->source) slice = nullptr;
#ifdef IPAD_STRIP_NORMALS
            // A replacement material may start reading previously unused normals.
            if (slice && slice->page->mesh().stride != mesh.stride())
                for (unsigned pass = 0; pass < mat->pass_count(); ++pass)
                    if (layers[pass].reflection) slice = nullptr;
#endif
        } else slice = nullptr;
#elif defined(IPAD_BATCH_COMPARE)
        if (batch_probe::enabled && next) {
            const auto* peer = next->material();
            mayJoin = peer && peer->pass_count() == mat->pass_count() &&
                      peer->textures()[0] == mat->textures()[0];
        }
#endif
        unsigned passes = mat->pass_count();
#if defined(IPAD_LAYER_LOD_METRES) && defined(THUG2_STATIC_STRIPS)
        // The forced diagnostic also includes standalone world strips.
        const bool eligible = passes > 1 && !mesh.per_vertex_data() && !mesh.per_vertex_bytes() &&
#ifndef IPAD_LAYER_LOD_ALL
                              slice && slice->page &&
#endif
                              m.blend == Blend::Replace &&
                              m.writeDepth && !mat->texture_anim() && !(mat->pass_flags()[0] & (1 | 8));
        const bool reduced = simplify && eligible;
#if defined(IPAD_CITY_ROUTE) || defined(IPAD_GAME_LOD)
        static unsigned samples{}, candidates{}, simplified{}, removed{};
        candidates += eligible;
        simplified += reduced;
        if (reduced) removed += passes - 1;
        if (++samples == 16384) {
            SDL_Log("layerlod metres=%u samples=%u candidates=%u simplified=%u removed=%u",
                    unsigned(IPAD_LAYER_LOD_METRES), samples, candidates, simplified, removed);
            samples = candidates = simplified = removed = 0;
        }
#endif
        // The base layer owns alpha testing. Keep its UV, wrap, tint and depth state.
        if (reduced) passes = 1;
#endif
        if (!current_view(view) || !draw_layers(view, v, std::span(layers).first(passes), mayJoin, slice))
            return false;
#ifdef IPAD_RESIDENCY_AUDIT
        // Without a slice draw_layers issues exactly one immediate client draw.
        // Queued ranges are counted at issue_layers after merging.
        if (!slice) {
            const auto kind = !staticWorld ? residency::dynamicLayer :
                originalSlice->page ? residency::stale :
                originalSlice->skippedSolo ? residency::solo : residency::unprepared;
            residency::record(kind, count, v.count * v.stride);
        }
#endif
#ifdef IPAD_ISOLATE
        if (building && building->mesh==&mesh) {
            building->copy(v);
            building->planes=layers;
            building->count=passes;
            building->slice=slice;
            building->kind=Frozen::layer;
        }
#endif
        ++stats.layered;
#ifdef IPAD_ALGORITHM_AUDIT
        stripAudit.note(v, view, std::span(layers).first(mat->pass_count()));
#endif
    } else {
#ifdef IPAD_ALGORITHM_AUDIT
        if (!objectsActive) stripAudit.size = 0;
#endif
        finish_layers();
        if (!objectsActive) {
            if (!current_view(view) || !world_backend().begin(view))
                return false;
            objectsActive = true;
        }
#ifdef IPAD_BATCH_COMPARE
        ++batch_probe::counts.strips;
        bool batched = false;
#ifndef THUG2_STATIC_STRIPS
        if (batch_probe::enabled) {
            // Look ahead only to avoid copying isolated meshes. The second
            // strip must still match the full resolved material and layout.
            if (!pending.empty()) {
                batched = pending.append(v, m);
                if (batched) ++batch_probe::counts.merged;
                else flush_strips();
            }
            if (!batched && next) {
                auto* peer = next->material();
                if (peer && peer->pass_count() == 1 && !(peer->pass_flags()[0] & (1 | 8)) &&
                    peer->textures()[0] == mat->textures()[0])
                    batched = pending.append(v, m);
            }
            if (batched) batch_probe::counts.bytes += v.count * v.stride;
        }
#endif
        if (!batched)
#endif
            draw_strip(v, m);
#ifdef IPAD_ISOLATE
        if (building && building->mesh==&mesh) {
            building->copy(v);
            building->surface=m;
            building->kind=Frozen::strip;
        }
#endif
#ifdef IPAD_RESIDENCY_AUDIT
        if (staticWorld) residency::record(residency::direct, count, v.count * v.stride);
#endif
#ifdef IPAD_ALGORITHM_AUDIT
        Layer single{};
        single.surface = m;
        stripAudit.note(v, view, {&single, 1});
#endif
    }
    renderer().count_draw(count - 2);
    ++stats.direct;
    if (mesh.per_vertex_data())
        ++stats.directSkin;
    return true;
}
} // namespace render::mobile
