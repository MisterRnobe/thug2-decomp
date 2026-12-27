#ifdef IPAD_BOXES
#include "platform/boxes.h"
#include "platform/walk_profile.h"
#include "platform/walk_cache.h"
#include "render_mobile/gles/raster_test.h"
#endif
#ifdef IPAD_FAR
#include "platform/far.h"
#include <map>
#include <cstdio>
#include <string>
#include <SDL3/SDL.h>
#endif
#ifdef IPAD_SECTORS
#include "render_mobile/sectors.h"
#endif
#include "render_mobile/gles/retina_probe.h"
#include "render_mobile/hlod_probe.h"
#ifdef IPAD_GEOMETRY_PROBE
#include "render_mobile/geometry_probe.h"
#endif
#include "render_mobile/gles/order_probe.h"
#include "platform/ipad_algorithm_audit.h"
#ifdef IPAD_ALGORITHM_AUDIT
#include "visibility_replay.h"
#endif
#include "render_mobile/gles/world_probe.h"
#include "world.h"
#ifdef IPAD_BO_WORLD
#include "gles/boston_store.h"
#endif
#if defined(IPAD_BO_WORLD) || defined(IPAD_FACADES)
#include "engine/gfx/engine_parts.h"
#endif
#include "scene.h"
#ifdef IPAD_WORLD_ATLAS
#include "world_atlas.h"
#endif
#if defined(IPAD_PVS_BASE) || defined(IPAD_PVS_TEST)
#include "pvs.h"
#endif
#include "gles/bake_probe.h"
#include "gles/compiled_material.h"
#include "gles/residency_probe.h"
#include "candidates.h"
#include "pass_queue.h"
#include "render_pc/scene_render.h"
#include "render_pc/shadow_base.h"
#include "render_pc/pc_billboards.h"
#include "render_pc/outline_draw.h"
#include "engine/gfx/surface_material.h"
#include "visibility.h"
#include "node_range.h"
#ifdef THUG2_STATIC_STRIPS
#include "static_strip.h"
#include "gles/batch_probe.h"
#endif
#include "platform/crt.h"
#include "platform/mesh_inventory.h"
#if defined(IPAD_FACADES) && !defined(IPAD_GAME_LOD)
#include "platform/cube_visibility.h"
#include "platform/route_atlas.h"
#include "platform/bvh_probe.h"
#include "platform/packed_pvs.h"
#include <memory>
#endif
#include "mobile_range.h"
#include "render_pc/mesh_list.h"
#include "render_pc/sub_mesh.h"
#include "engine/gfx/occlusion.h"
#include "engine/gfx/render_camera.h"
#include "engine/gfx/renderer.h"
#include "engine/gfx/view_setup.h"
#include <algorithm>
#include <chrono>
#include <numeric>
#include <unordered_map>

namespace render::mobile {
#ifdef IPAD_FACADES
void archPass(std::vector<unsigned>&,std::span<MeshRef* const>,const std::vector<uint32_t>&,unsigned);
#endif
#ifdef IPAD_WALK_GROUP
std::span<const uint16_t> walk_indices(const Scene::Entry&);
#endif
#ifdef IPAD_ISOLATE
void packet_pass();
bool packet_draw(const MeshRef&,bool);
#endif
namespace {
#ifdef IPAD_FAR
// Match the offline BO index once, before sampling. Use bounds alone only
// when all candidates agree on the group (e.g. a material was replaced).
#ifdef IPAD_GAME_LOD
constexpr bool building_lod() { return true; }
constexpr bool building_pass() { return true; }
bool load_buildings()
{
    // QEM geometry and its atlas are sufficient. No box projections or route files.
    static const bool loaded = [] {
        const auto* base = SDL_GetBasePath();
        if (!base || !island::relief::load(base, 2048) || !island::relief::resident::enabled)
            return false;
        island::boxes::side = 2048;
        std::vector<island::relief::Corner>().swap(island::relief::alternatePool);
        std::vector<island::relief::Corner>().swap(island::relief::pool);
        return true;
    }();
    return loaded;
}
#elif defined(IPAD_FACADES)
bool building_pass() { return island::mode=='J'; }
bool building_lod() { return building_pass() && island::drive::on; }
bool load_buildings() { return island::boxes::load() && island::relief::resident::enabled; }
#endif
struct FarTable {
    using Key=std::array<float,4>;
    std::map<Key,std::vector<unsigned>> byBounds;
    std::vector<island::far::Row> rows;
    FarTable() {
        auto* base=SDL_GetBasePath();
        if(!base) return;
        auto* f=std::fopen((std::string(base)+"BO.far").c_str(),"rb");
        if(!f) return;
        rows.resize(3973);
        bool valid=std::fread(rows.data(),sizeof(rows[0]),rows.size(),f)==rows.size() && std::fgetc(f)==EOF;
        std::fclose(f);
        if(!valid) return;
        for(unsigned i=0;i<rows.size();++i){
            auto& r=rows[i];
            if(!r.group || (r.group>=island::far::unknown && r.group<island::far::office) || r.group>island::far::last){byBounds.clear();return;}
            byBounds[{r.centre[0],r.centre[1],r.centre[2],r.radius}].push_back(i);
        }
    }
    int find(const MeshRef& mesh,bool strict=false) const {
        auto c=mesh.centre();
        auto it=byBounds.find({c[0],c[1],c[2],mesh.radius()});
        if(it==byBounds.end()) return -1;
        auto mat=mesh.material();
        int match=-1;
        for(auto id:it->second) if(mat && rows[id].material==mat->checksum()) {
            if(match>=0 && (strict || rows[match].group!=rows[id].group))return -1;
            match=id;
        }
        if(strict || match>=0)return match;
        for(auto id:it->second) if(rows[id].group!=rows[it->second.front()].group)return -1;
        return it->second.front();
    }
};
#endif
struct Level {
#ifdef IPAD_FAR
#ifdef IPAD_FACADES
    struct Lod {
        const island::relief::Mesh* model{};
        unsigned material{};
        unsigned char tier=255;
    };
    std::vector<Lod> lod;
    unsigned lodEpoch{};
#endif
    unsigned farGeneration{};
    std::vector<uint8_t> farMask;
#endif
#ifdef IPAD_BO_WORLD
    std::vector<boston::Binding> baked;
#endif
#ifdef IPAD_SECTORS
    sectors::Plan plan;
#endif
#ifdef IPAD_COMPILED_MATERIAL
    compiled::Table materials;
#endif
#if defined(IPAD_PVS_BASE) || defined(IPAD_PVS_TEST)
    pvs::Filter pvsFilter;
#endif
#ifdef IPAD_HLOD_PROBE
    hlod::Level clusters;
#endif
#ifdef IPAD_GEOMETRY_PROBE
    std::vector<geometry_probe::Mesh> geometry;
#endif
#ifdef IPAD_BAKE_POTENTIAL_PROBE
    std::vector<bake::Record> bakeRecords;
#endif
#ifdef THUG2_STATIC_STRIPS
    StaticStrips strips;
#endif
#if defined(IPAD_LAYER_LOD_METRES) && !defined(IPAD_LAYER_LOD_ALL)
    std::vector<unsigned char> distant;
#endif
    Visibility tree;
#if defined(IPAD_FACADES) && !defined(IPAD_GAME_LOD)
    island::bvh::Cache probeCache;
    std::unique_ptr<island::packed_pvs::Cache> cellCache;
#endif
    NodeRange ranges;
    std::vector<const Scene::Entry*> commands;
    Candidates candidates;
    std::vector<MeshRef*> meshes;
    std::vector<Bounds> bounds;
    std::vector<unsigned> order;
#ifdef IPAD_WORLD_ATLAS
    std::vector<unsigned> atlasOrder;
#endif
};
std::unordered_map<SceneRef*, std::array<Level, 2>>& levels()
{
    static std::unordered_map<SceneRef*, std::array<Level, 2>> data;
    return data;
}
Bounds sphere(const MeshRef& mesh) { return {mesh.centre(), mesh.radius()}; }
auto meshes(SceneRef& scene, bool late)
{
    auto list = scene.mesh_run();
    auto split = std::min(list.size(), static_cast<size_t>(std::max(0, scene.first_transparent())));
    return late ? list.subspan(split) : list.first(split);
}
#ifdef IPAD_SECTORS
bool sectorMaterial(const MeshRef& mesh)
{
    auto* mat=mesh.material();
    return mat && mat->pass_count() && mat->pass_count()<=4 && !mat->texture_anim() &&
           !mat->depth_bias() && !(mesh.flags() & (4|0x100)) &&
           !(mat->blend_modes()[0]&0xffffff) && !(mat->pass_flags()[0] & (1|2|8|0x400|0x800));
}
void buildSectors(Level& level,const std::vector<uintptr_t>& keys)
{
    auto& p=level.plan;
    p={};
    p.order=level.order;
    p.membership.resize(keys.size());
    std::vector<sectors::Key> tags(keys.size());
    for (unsigned i=0;i<keys.size();++i) {
        auto& mesh=*level.meshes[i];
        if (!sectorMaterial(mesh)) continue;
        auto& tag=tags[i];
        // Static depth-writing layered geometry can separate two compatible
        // strips. Keep the layered draws in their relative order at run end.
        if (!keys[i] || !level.commands[i]) {
            if (mesh.material()->pass_count()>1 && !mesh.per_vertex_data() && !mesh.billboard())
                tag.texture=UINTPTR_MAX;
            continue;
        }
        if (!sectors::locate(level.bounds[i].centre,IPAD_SECTOR_METRES,tag.cell)) continue;
        tag.texture=keys[i];
        tag.page=level.commands[i]->page;
        tag.material=reinterpret_cast<uintptr_t>(mesh.material());
    }
    for (auto start=p.order.begin();start!=p.order.end();) {
        if (!tags[*start].texture) { ++start; continue; }
        auto end=std::find_if(start,p.order.end(),[&](unsigned i){return !tags[i].texture;});
        std::stable_sort(start,end,[&](unsigned a,unsigned b){return tags[a]<tags[b];});
        while (start!=end) {
            const auto& tag=tags[*start];
            auto next=std::find_if(start,end,[&](unsigned i){return tags[i]!=tag;});
            if (tag.material && next-start>=2) {
                auto& group=p.groups.emplace_back();
                group.material=tag.material;
                for (auto it=start;it!=next;++it) {
                    p.membership[*it]=unsigned(p.groups.size());
                    sectors::append(group,*level.commands[*it],*it);
                }
            }
            start=next;
        }
    }
}
unsigned submitSector(const Level& level,const ScenePass& pass,const PassQueue& queue,size_t j)
{
    const unsigned i=queue.draws[j], id=level.plan.membership[i];
    if (!id) return 0;
    const auto& group=level.plan.groups[id-1];
    unsigned extra{};
    unsigned count=sectors::selection(group,queue.mask,i,extra);
    if (!count || j+count>queue.draws.size()) return 0;
    unsigned cursor=0;
    for (auto& member:group.members) {
        unsigned k=member.index;
        if (queue.mask[k] && queue.draws[j+cursor++]!=k) return 0;
        const auto& mesh=*level.meshes[k];
        if ((level.candidates.movers[k>>5] & (1u<<(k&31))) ||
            !(mesh.flags()&0x40) || (mesh.flags()&0x210) || unsigned(pass.viewport)>=8 ||
            !(mesh.viewports()&(1u<<pass.viewport)) || level.bounds[k]!=sphere(mesh) ||
            reinterpret_cast<uintptr_t>(mesh.material())!=group.material ||
            !sectorMaterial(mesh) || !sectors::valid(mesh,member.source)) {
            ++sectors::counts.rejected;
            return 0;
        }
    }
    Scene::Entry combined=*level.commands[i];
    combined.sector=&group.indices;
    if (!submit(*level.meshes[i],false,&combined)) return 0;
    ++sectors::counts.groups;
    sectors::counts.saved+=count-1;
    sectors::counts.extra+=extra;
    return count;
}
#endif
void build(SceneRef& scene, bool late)
{
    auto list = meshes(scene, late);
    auto& level = levels()[&scene][late];
    level.meshes.assign(list.begin(), list.end());
#ifdef IPAD_COMPILED_MATERIAL
    level.materials.build(list);
#endif
    level.bounds.clear();
#ifdef IPAD_BO_WORLD
    if(!late){
        level.baked.clear();
        for(auto* mesh:list)level.baked.push_back(list.size()>1000 ? boston::bind(*mesh) : boston::Binding{});
        SDL_Log("Boston world matches %u / %u",unsigned(std::count_if(level.baked.begin(),level.baked.end(),
            [](auto& b){return b.material!=nullptr;})),unsigned(list.size()));
    }
#endif
#ifdef IPAD_GEOMETRY_PROBE
    level.geometry.clear();
    for (auto* mesh : list) level.geometry.push_back(geometry_probe::inspect(*mesh));
#endif
    level.commands.assign(list.size(), nullptr);
#ifdef IPAD_BAKE_POTENTIAL_PROBE
    level.bakeRecords.resize(list.size());
#endif
    level.order.resize(list.size());
    std::iota(level.order.begin(), level.order.end(), 0u);
    std::vector<uintptr_t> keys;
    keys.reserve(list.size());
    for (auto* mesh : list) {
        level.bounds.push_back(sphere(*mesh));
#ifdef IPAD_BAKE_POTENTIAL_PROBE
        auto& record = level.bakeRecords[keys.size()];
        record = bake::inspect(*mesh, late);
#ifdef IPAD_BAKE_PROXY
        if (bake::candidate(record.kind)) {
            if (!proxy_layer(*mesh, true, &level.commands[keys.size()])) record.kind = bake::layout;
            keys.push_back(0);
            continue;
        }
#endif
#endif
        keys.push_back(prepare(*mesh, late, &level.commands[keys.size()]));
    }
#ifdef IPAD_HLOD_PROBE
    if (!late) {
        level.clusters.start(list.size());
        for (unsigned i=0; i<list.size(); ++i) {
            auto* mesh = list[i];
            auto* mat = mesh->material();
            if (!keys[i] || !level.commands[i] || !mat || mat->pass_count()!=1 ||
                mat->texture_anim() || mat->depth_bias() || (mat->blend_modes()[0]&0xffffff) ||
                (mat->pass_flags()[0] & (1|2|8|0x400|0x800)) || (mesh->flags() & 0x104)) continue;
            int state = mat->alpha_ref() | (bool(mat->two_sided())<<8) | (mat->pass_flags()[0]&0x1000);
            for (unsigned j=0; j<2; ++j)
                if (level.bounds[i].radius*.0254f <= (4u<<j))
                    level.clusters.grids[j].add(i,level.bounds[i].centre,state,8u<<j);
        }
    }
#endif
#ifdef IPAD_PVS_TEST
    if (!late && list.size()>1000) {
        auto& f = level.pvsFilter;
        if (f.table.bounds.empty()) {
            auto* file = std::fopen("/Applications/THUG2.app/" IPAD_PVS_CITY ".mvis","rb");
            if (file) {
                if (!f.table.read(file)) std::fprintf(stderr,"pvs invalid table\n");
                std::fclose(file);
            }
        }
        f.bind(level.bounds);
        auto missing = std::count(f.ids.begin(),f.ids.end(),-1);
        std::fprintf(stderr,"pvs load %u meshes=%u unmatched=%u walls=%u\n",unsigned(f.table.bits.size()*4),
                     unsigned(f.ids.size()),unsigned(missing),unsigned(f.table.walls.size()));
    }
#endif
    level.tree.build(level.bounds);
#if defined(IPAD_FACADES) && !defined(IPAD_GAME_LOD)
    level.probeCache={};
    level.cellCache.reset();
#endif
    level.ranges.build(level.tree);
    level.candidates.build(list);
#ifdef IPAD_FACADES
    level.lod.clear();
    if(building_pass() && !late && list.size()>1000){
        static const FarTable table;
        // Do not allocate the Boston atlas when entering another level.
        const bool matched = std::any_of(list.begin(),list.end(),[&](const auto* mesh){
            return table.find(*mesh,true)>=0;
        });
        if(!matched){
            level.lod.clear();
        }else if(!load_buildings()){
            ++island::errors;
        }else{
            level.lod.resize(list.size());
            unsigned bound=0;
            for(unsigned i=0;i<list.size();++i){
                auto id=table.find(*list[i],true);
                if(id<0)continue;
                auto it=island::relief::alternate.find(id);
                if(it==island::relief::alternate.end())continue;
                level.lod[i]={&it->second,table.rows[id].material,255};
                ++bound;
            }
            SDL_Log("drive bound %u %u",bound,unsigned(list.size()));
        }
    }
#endif
    if (late) {
#ifdef THUG2_STATIC_STRIPS
        level.strips.build(list, level.order);
#endif
        return;
    }
    // Zero keys remain ordering barriers. Keep layered strips together
    // after page-backed meshes within each sortable opaque run.
    for (auto first = level.order.begin(); first != level.order.end();) {
        if (!keys[*first]) {
            ++first;
            continue;
        }
        auto last = std::find_if(first, level.order.end(), [&](unsigned i) { return !keys[i]; });
        std::stable_sort(first, last, [&](unsigned a, unsigned b) {
#ifdef IPAD_GROUP_OPAQUE
            if (bool(level.commands[a]) != bool(level.commands[b]))
                return level.commands[a] != nullptr;
#endif
            return keys[a] < keys[b];
        });
        first = last;
    }
#ifdef IPAD_SECTORS
    buildSectors(level,keys);
#endif
#ifdef IPAD_WORLD_ATLAS
    // Keep every original ordering barrier. Only reorder the same opaque
    // runs which are already sorted by texture in the regular renderer.
    level.atlasOrder=level.order;
    for (auto first=level.atlasOrder.begin(); first!=level.atlasOrder.end();) {
        if (!keys[*first]) { ++first; continue; }
        auto last=std::find_if(first,level.atlasOrder.end(),[&](unsigned i){ return !keys[i]; });
        auto key=[&](unsigned i) {
            auto* command=level.commands[i];
            return command && command->atlasKey ? command->atlasKey : keys[i];
        };
        std::stable_sort(first,last,[&](unsigned a,unsigned b){ return key(a)<key(b); });
        first=last;
    }
#endif
#ifdef THUG2_STATIC_STRIPS
    level.strips.build(list, level.order);
#ifdef IPAD_LAYER_GAPS
    for (auto& slice : level.strips.slices) slice.opaquePass = true;
#endif
#endif
}
} // namespace
void bounds_changed(const MeshRef* mesh)
{
    for (auto& entry : levels())
        for (auto& level : entry.second)
            level.candidates.changed(mesh);
}
void clear_levels()
{
#ifdef THUG2_RESIDENT_STRIPS
    for (auto& pair : levels())
        for (auto& level : pair.second) level.strips.release();
#endif
    levels().clear();
}
namespace {
bool visible(const MeshRef& mesh, const ScenePass& pass, const Bounds* cached
#if defined(IPAD_FACADES) && !defined(IPAD_GAME_LOD)
             , const island::box_probe::Frustum* frustum=nullptr, unsigned index=0
#endif
             )
{
    if (!(mesh.flags() & 0x40) || (mesh.flags() & 0x210) || (pass.keep && !pass.keep(&mesh)))
        return false;
    if (pass.flags & kRenderNoCulling)
        return true;
    if (unsigned(pass.viewport) >= 8 || !(mesh.viewports() & (1u << pass.viewport)))
        return false;
    const auto b = cached ? *cached : sphere(mesh);
    const auto centre = sphere_of(b.centre, b.radius);
#if defined(IPAD_FACADES) && !defined(IPAD_GAME_LOD)
    if(frustum && cached){
        auto& box=island::box_probe::boxes[index];
        if(box.lo[0]<=box.hi[0]){
            if(!frustum->filtered && !frustum->visible(box))return false;
            // Keep the sphere-derived ordering and material LOD distance.
            auto v=frustum->view;
            float z=b.centre[0]*v[2]+b.centre[1]*v[6]+b.centre[2]*v[10]+v[14];
            view_setup().set_last_sphere_distance(-z-b.radius);
            return !(pass.flags & kRenderOcclusion) || !sphere_occluded(&centre,{.radius=b.radius,.weight=1});
        }
    }
#endif
    return sphere_in_view(&centre, b.radius) &&
           (!(pass.flags & kRenderOcclusion) || !sphere_occluded(&centre, {.radius = b.radius, .weight = 1}));
}

void collect(SceneRef& scene, const ScenePass& pass, bool late, PassQueue& queue)
{
    WORLD_SCOPE(visibility);
    const auto list = meshes(scene, late);
    const bool world = pass.world_geometry && !(pass.flags & kRenderNoCulling);
    Level* level = world ? &levels()[&scene][late] : nullptr;
    bool sparse = world && sparseVisibility;
#ifdef IPAD_ALGORITHM_AUDIT
    sparse = false;
#endif

#if defined(IPAD_LAYER_LOD_METRES) && !defined(IPAD_LAYER_LOD_ALL)
    if (world && !late) level->distant.resize(list.size());
#endif
#ifdef IPAD_ALGORITHM_AUDIT
    if (world) ipad_audit::current[ipad_audit::worldMeshes] += list.size();
    static VisibilityReplay replay;
    const bool sample = world && world_probe::active;
    if (sample) replay.start(list.size());
#endif
#if defined(IPAD_FACADES) && !defined(IPAD_GAME_LOD)
    island::box_probe::Frustum frustum;
    const bool routeTest=island::atlas::active && island::atlas::enabled && world && !late &&
        sparse && fastLevel && !mobile_range::metres && !renderer().current_world_transform() &&
        list.size()==island::atlas::ids.size() && island::atlas::bindScene(list);
    const bool boxTest=routeTest || (island::box_probe::ready && (island::soc::enabled || island::bvh::active) && island::cube::checked &&
        world && !late && sparse && list.size()==island::box_probe::boxes.size() &&
        !renderer().current_world_transform());
    // Frozen Flat comparisons retain NEON in the reference capture.
    const unsigned probe=routeTest ? island::bvh::flatNeon :
        !boxTest || !island::bvh::active ? 0 :
        island::soc::enabled ? island::bvh::mode :
        island::bvh::mode==island::packed_pvs::mode ? island::bvh::flatNeon :
        island::bvh::mode==island::bvh::flatNeon ? 2 : 0;
    if(boxTest)frustum.setup(renderer());
#if defined(__ARM_NEON)
    const bool useCells=probe==island::packed_pvs::mode && fastLevel && !mobile_range::metres &&
        island::cube::enabled && list.size()==2938 && island::yaw_pvs::available();
    const bool bypass=useCells || (probe==island::bvh::flatNeon && fastLevel && !mobile_range::metres);
#else
    constexpr bool bypass=false,useCells=false;
#endif
#else
    constexpr bool bypass=false,useCells=false,routeTest=false;
#endif
    queue.start(list.size(), !world || (bypass && !useCells && !routeTest));
    if (level) {
        WORLD_SCOPE(tree);
        if (!std::equal(list.begin(), list.end(), level->meshes.begin(), level->meshes.end())) {
            build(scene, late);
            preload_geometry();
        }
        (late ? stats.lateTotal : stats.total) += list.size();
        const auto& camera = renderer().render_camera().position;
        if (sparse && !bypass) level->candidates.start();
        const bool packed = fastLevel && mobile_range::metres;
        if (packed) level->ranges.update(camera);
#if defined(IPAD_FACADES) && !defined(IPAD_GAME_LOD)
        if(probe && !useCells && level->probeCache.packets.empty())
            level->probeCache.build(level->tree,level->bounds);
        if(bypass){
            // PVS and NEON clear rejected bits. Movers survive both masks.
            if(routeTest)island::atlas::select(renderer().render_camera(),level->candidates);
            else if(!useCells)island::bvh::selectAll(level->candidates.words,list.size());
            ++island::bvh::flatPasses;
        } else
#endif
        level->tree.visit_indexed(
            [&](const Bounds& b, unsigned count, unsigned index) {
                ++stats.nodes;
                const auto mask = packed ? level->ranges.outside[index] : 1u;
                bool rejected;
                if (mask == 1) {
                    rejected = mobile_range::outside(camera, b.centre, b.radius);
                } else {
                    rejected = mask != 0;
#ifdef IPAD_LEVEL_COMPARE
                    if (verifyRange) {
                        ++rangeChecks;
                        const bool reference = mobile_range::outside(camera, b.centre, b.radius);
                        if (reference != rejected) ++rangeErrors;
                        rejected = reference;
                    } else
#endif
                    if (rejected) ++mobile_range::rejected;
                }
                if (rejected) {
                    mobile_range::rejected += count - 1;
                    return false;
                }
#if defined(IPAD_FACADES) && !defined(IPAD_GAME_LOD)
                if(probe&1){
                    ++island::bvh::stats.nodes;
                    if(frustum.intersects(level->probeCache.nodes[index]))return true;
                    ++island::bvh::stats.skipped;
                    return false;
                }
#endif
                auto centre = sphere_of(b.centre, b.radius);
                return sphere_in_view(&centre, b.radius);
            },
            [&](unsigned i) {
                queue.mask[i] = 1;
                if (sparse) level->candidates.mark(i);
#ifdef IPAD_ALGORITHM_AUDIT
                if (sample) replay.emitted.push_back(i);
#endif
            });
#if defined(IPAD_FACADES) && !defined(IPAD_GAME_LOD)
        if(useCells){
            if(!level->cellCache)level->cellCache=std::make_unique<island::packed_pvs::Cache>();
            level->cellCache->apply(renderer().render_camera(),frustum,level->candidates);
            frustum.filtered=true;
        } else if (!late && sparse && island::cube::active && (island::cube::enabled || island::inventory::omit))
        {
            island::cube::apply(list,camera,level->candidates,queue.mask);
            if(island::cube::checked)
                island::soc::apply(list,renderer().render_camera(),level->candidates,queue.mask);
        }
#endif
#if defined(IPAD_PVS_BASE) || defined(IPAD_PVS_TEST)
        if (!late && sparse && list.size()>1000 && residency::active) {
            auto& f = level->pvsFilter;
            auto& c = level->candidates;
            for (auto word : c.words) f.candidates += std::popcount(word);
            const bool enabled = (pass.flags & kRenderOcclusion) && !occlusion_off();
            const auto polygons = occluder_polygons();
#ifdef IPAD_PVS_TEST
            if (enabled && f.ready(polygons)) f.rejected += f.apply(camera,c.words,c.movers,queue.mask);
#endif
            if (++f.samples%120==0) {
                std::fprintf(stderr,"pvs_stats %u %u %u %u %u %u\n",f.samples,f.candidates,f.rejected,
                             f.hits,unsigned(polygons.size()),unsigned(enabled));
                f.candidates=f.rejected=f.hits=0;
            }
        }
#endif
#ifdef IPAD_ALGORITHM_AUDIT
        if (sample) {
            using namespace std::chrono;
            auto& counters = ipad_audit::current;
            auto time = [&](ipad_audit::Field field, auto work) {
                const auto start = steady_clock::now();
                work();
                counters[field] += duration_cast<nanoseconds>(steady_clock::now() - start).count();
            };
            auto full = [&] {
                time(ipad_audit::scanNs, [&] {
                    replay.full_scan([&](unsigned i) { return level->bounds[i] != sphere(*list[i]); });
                });
            };
            auto bits = [&] { time(ipad_audit::bitNs, [&] { replay.bit_scan(); }); };
            // Alternate separately for opaque and late passes.
            static bool flip[2]{};
            flip[late] = !flip[late];
            if (flip[late]) {
                full();
                bits();
            } else {
                bits();
                full();
            }
            ++counters[ipad_audit::replayPasses];
            counters[ipad_audit::mismatch] += replay.original != replay.sparse;
        }
#endif
    }
    const unsigned first = std::clamp(scene.first_flagged() - scene.first_transparent(), 0, int(list.size()));
    const unsigned end = first + std::clamp(scene.flagged_count(), 0, int(list.size() - first));
    const bool split = !late && (pass.flags & kRenderNearFirst) && scene.first_transparent() < 4096;
#ifdef IPAD_VISIBILITY_COMPARE
    if (sparse && verifyVisibility) {
        ++visibilityChecks;
        for (unsigned i = 0; i < list.size(); ++i) {
            if (!level->candidates.contains(i) && level->bounds[i] != sphere(*list[i])) {
                ++visibilityErrors;
                sparse = false;
                break;
            }
        }
    }
#endif
#ifdef IPAD_FACADES
    const bool liveLod=level && !late && building_lod() &&
        !level->lod.empty() && !pass.keep && !renderer().submit_locked() &&
        !renderer().instance_colour_on() && !outline_draw::flat_on() && !engine_parts().suppress_draw();
    if(liveLod && level->lodEpoch!=island::drive::epoch){
        level->lodEpoch=island::drive::epoch;
        for(auto& slot:level->lod)slot.tier=255;
    }
#endif
#if defined(IPAD_FACADES) && !defined(IPAD_GAME_LOD)
#if defined(__ARM_NEON)
    if(!useCells && (probe&2) && fastLevel){
        level->probeCache.filter(frustum,level->candidates,queue.mask);
        frustum.filtered=true;
    }
#endif
#endif
    auto test = [&](unsigned i) {
        auto& mesh = *list[i];
        // Scripted movers can leave the bounds recorded at load time.
        if (level && !routeTest && !useCells && !queue.mask[i] && level->bounds[i] == sphere(mesh))
            return;
#ifdef IPAD_ALGORITHM_AUDIT
        const bool rescued = world && !queue.mask[i];
        if (world) ++ipad_audit::current[rescued ? ipad_audit::rescued : ipad_audit::treeCandidates];
#endif
        queue.mask[i] = 0;
        if (world)
            ++(late ? stats.lateCandidates : stats.candidates);
#ifdef IPAD_FAR
        if(world && island::far::omit && level->farGeneration==island::far::generation &&
           i<level->farMask.size() && island::far::drop(level->farMask[i])){
            ++island::far::skipped;
            return;
        }
#endif
        const Bounds* cached = nullptr;
        if (fastLevel && sparse && !(level->candidates.movers[i >> 5] & (1u << (i & 31)))) {
            cached = &level->bounds[i];
#ifdef IPAD_LEVEL_COMPARE
            if (verifyRange && *cached != sphere(mesh)) ++rangeErrors;
#endif
        }
#ifdef IPAD_FACADES
        if(world && (island::walk_cache::benchmark || island::walk_cache::costRequested)){
            namespace wc=island::walk_cache;
            auto* mat=mesh.material();
            bool bias=mat && mat->depth_bias();
            if(bias && (wc::probe==wc::decalsOff || (late && wc::probe==wc::lateBias) ||
                         (!late && wc::probe==wc::opaqueBias)))return;
            if(late && !bias && wc::probe==wc::lateNonBias)return;
            if(late && wc::probe==wc::lateBlend && mat && mat->pass_count() &&
               (mat->blend_modes()[0]&0xffffff))return;
            if((wc::probe==wc::farOff || (bias && wc::probe==wc::farBias) || (late && (wc::probe==wc::nearLate || wc::probe==wc::farLate || wc::probe==wc::late80 || wc::probe==wc::late100)))
                && !(level->candidates.movers[i>>5]&(1u<<(i&31)))){
                const auto& eye=renderer().render_camera().position;
                auto b=sphere(mesh);
                float dx=eye[0]-b.centre[0],dy=eye[1]-b.centre[1],dz=eye[2]-b.centre[2];
                float limit=b.radius+(wc::probe==wc::late80 ? 80.f : wc::probe==wc::late100 ? 100.f : 60.f)/.0254f;
                if((dx*dx+dy*dy+dz*dz>limit*limit)!=(wc::probe==wc::nearLate))return;
            }
        }
#endif
        if (!visible(mesh, pass, cached
#if defined(IPAD_FACADES) && !defined(IPAD_GAME_LOD)
                     , boxTest?&frustum:nullptr,i
#endif
                     ))
            return;
#ifdef IPAD_FAR
#ifdef IPAD_FACADES
        if(liveLod){
            auto& slot=level->lod[i];
            if(slot.model && level->bounds[i]==sphere(mesh) && mesh.material() &&
               !(island::walk_cache::biasUnits && mesh.material()->depth_bias()) &&
               mesh.material()->checksum()==slot.material &&
               !(level->candidates.movers[i>>5]&(1u<<(i&31)))){
                const auto& camera=renderer().render_camera().position;
                if(island::walk_profile::active){
                    unsigned id=slot.model->id;
                    island::walk_profile::current.ids[id/8]|=1u<<(id%8);
                }
                const auto& b=level->bounds[i];
                float dx=camera[0]-b.centre[0],dy=camera[1]-b.centre[1],dz=camera[2]-b.centre[2];
                float d=(std::sqrt(dx*dx+dy*dy+dz*dz)-b.radius)*.0254f;
                constexpr float cuts[]={60,95,140};
                unsigned tier=slot.tier==255?0:slot.tier;
                float margin=slot.tier==255?0.f:4.f;
                while(tier<3 && d>cuts[tier]+margin)++tier;
                while(tier && d<cuts[tier-1]-margin)--tier;
                auto& stats=island::drive::counts;
                if(slot.tier!=255 && tier!=slot.tier)++stats.switched;
                slot.tier=tier;
                if(tier){
                    namespace buffers=island::relief::resident;
                    auto r=slot.model->levels[tier-1];
                    if(buffers::frame.size()+r.count<=65536){
                        buffers::frame.insert(buffers::frame.end(),buffers::indices.begin()+r.first,
                                              buffers::indices.begin()+r.first+r.count);
                        ++stats.levels[tier-1];
                        return;
                    }
                    ++stats.overflow;
                }
            }
        }
#endif
        if(world && list.size()>1000 && island::far::scan){
            using namespace island::far;
            if(level->farGeneration!=generation){
                level->farGeneration=generation;
                level->farMask.assign(list.size(),0);
            }
            const auto& camera=renderer().render_camera().position;
            auto b=sphere(mesh);
            const float dx=camera[0]-b.centre[0],dy=camera[1]-b.centre[1],dz=camera[2]-b.centre[2];
            const float cutoff=b.radius+60.f*(100.f/2.54f);
            if(b.radius>=0 && dx*dx+dy*dy+dz*dz>cutoff*cutoff){
                static const FarTable table;
                const int id=table.find(mesh);
                unsigned group=id<0?unknown:table.rows[id].group;
#ifdef IPAD_FACADES
                if(group>=office && !island::relief::append(id,(std::sqrt(dx*dx+dy*dy+dz*dz)-b.radius)*.0254f))
                    group=unknown; // retain the original in both controls
#endif
                level->farMask[i]=group;
#ifdef IPAD_BOXES
                if(id>=0 && group>=office){
                    const auto& row=table.rows[id];
                    island::boxes::add(row.sector,row.lo,row.hi);
                }
#endif
                SDL_Log("far item %u %u %d %u %u",generation,group,id,unsigned(late),i);
            }
        }
#endif

#ifdef IPAD_ALGORITHM_AUDIT
        if (world) {
            ++ipad_audit::current[ipad_audit::visible];
            ipad_audit::current[ipad_audit::rescuedVisible] += rescued;
        }
#endif
        if (world)
            ++(late ? stats.lateVisible : stats.visible);
        const float depth = view_setup().last_sphere_distance();
#ifdef IPAD_HLOD_PROBE
        if (world && !late) level->clusters.depths[i] = depth*.0254f;
#endif
#ifdef IPAD_GEOMETRY_PROBE
        if (world && residency::active)
            geometry_probe::current.add(level->geometry[i], !late &&
                !(level->candidates.movers[i >> 5] & (1u << (i & 31))) &&
                level->bounds[i] == sphere(mesh),depth,mesh.radius());
#endif
#if defined(IPAD_LAYER_LOD_METRES) && !defined(IPAD_LAYER_LOD_ALL)
        // sphere_in_view records view depth minus radius, in inches.
        if (world && !late) level->distant[i] = depth > IPAD_LAYER_LOD_METRES / 0.0254f;
#endif
        if (split)
            mesh.set_depth(depth);
        queue.select(i, depth, split ? 600.f : 0.f);
        if (late && i >= first && i < end)
            queue.sorted.push_back({i, depth, 0});
    };
    if (sparse)
        level->candidates.each(test);
    else
        for (unsigned i = 0; i < list.size(); ++i) test(i);
    WORLD_SCOPE(order);
    if (!late) {
        auto order=level ? std::span<const unsigned>(level->order) : std::span<const unsigned>{};
#ifdef IPAD_WORLD_ATLAS
        if (level && world_atlas::enabled) order=level->atlasOrder;
#endif
#ifdef IPAD_SECTORS
        if (level && fastLevel && !pass.keep && sectors::enabled) order=level->plan.order;
#endif
        queue.opaque(order,split);
    } else
        queue.transparent(first, end, [](std::span<PassQueue::DepthItem> items) {
            using Item = PassQueue::DepthItem;
            crt::get_qsort(items.data(), items.size(), sizeof(Item), [](const void* a, const void* b) {
                auto x = static_cast<const Item*>(a)->depth, y = static_cast<const Item*>(b)->depth;
                return x < y ? -1 : x > y ? 1 : 0;
            });
        });
}

#ifdef IPAD_WALK_GROUP
#include "walk_queue.inl"
#endif
void run_pass(SceneRef& scene, const ScenePass& pass, bool late)
{
    WORLD_DETAIL(pass);
#if defined(IPAD_FACADES) && defined(IPAD_RASTER_TEST)
    island::matprobe::active=pass.world_geometry ? island::matprobe::selected : island::matprobe::off;
    const bool flatPass=pass.world_geometry && (
        (late && island::walk_cache::probe==island::walk_cache::lateFlat) ||
        island::arch::test==island::arch::fragmentOnly || (late && island::arch::test==island::arch::lateOnly));
    if(flatPass){raster_test::test=raster_test::flat;raster_test::variant=true;}
#endif
    using namespace std::chrono;
    // Render-thread scratch reused across instances. Submit the complete list
    // before invoking shadow and billboard passes that can change render state.
#ifdef ISLAND_GLES_AUDIT
    island::audit::Scope scope(pass.world_geometry ? (late ? 2 : 1) : 0);
#endif
    static PassQueue queue;
    const auto list = meshes(scene, late);
    const bool world = pass.world_geometry && !(pass.flags & kRenderNoCulling);
    const auto start = world ? steady_clock::now() : steady_clock::time_point{};
    const auto accepted = stats.accepted, batches = stats.batches;
#ifdef IPAD_FACADES
#ifndef IPAD_GAME_LOD
    if(island::inventory::hideTraffic && !pass.world_geometry && !list.empty()){
        auto* mat=list.front()->material();
        if(mat && island::inventory::vehicle(mat->checksum(),unsigned(list.size()),late))return;
    }
#endif
    const bool drivePass=building_pass() && world && !late && list.size()>1000;
    if(drivePass){
        island::relief::resident::frame.clear();
        if(island::manualView && island::viewCapture){
            static unsigned captured{};
            if(captured!=island::viewCapture){
                captured=island::viewCapture;
                auto& c=renderer().render_camera();
                SDL_Log("manual capture %u lod=%d eye %.4f %.4f %.4f back %.6f %.6f %.6f up %.6f %.6f %.6f fov %.3f",
                    captured,int(island::drive::on),c.position[0],c.position[1],c.position[2],
                    c.backward[0],c.backward[1],c.backward[2],c.up[0],c.up[1],c.up[2],c.angle);
                island::boxes::capture=int(captured);
            }
        }
        if(island::walk_profile::active){
            auto& f=island::walk_profile::current;
            auto& camera=renderer().render_camera().position;
            f.cx=camera[0];f.cy=camera[1];f.cz=camera[2];
        }
    }
#endif
#ifdef IPAD_WALK_GROUP
    WalkPacket* packet=nullptr;
    if(drivePass && island::walk_cache::timed && !pass.keep)
        packet=walk_collect(scene,pass,queue);
    else
#endif
        collect(scene, pass, late, queue);
#ifdef IPAD_FACADES
    if(drivePass && building_lod()){
        namespace data=island::relief::resident;
        ++island::drive::counts.passes;
        if(!data::frame.empty()){
            static std::vector<uint16_t> previous;
            if(previous!=data::frame){
                ++data::revision;
                previous=data::frame;
            }
            island::boxes::textured=island::boxes::haze=true;
            data::active=true;
            draw_far_boxes();
            data::active=false;
#ifdef IPAD_GAME_LOD
            static unsigned draws{};
            if (++draws == 1 || draws % 600 == 0) {
                const auto& s = island::drive::counts;
                SDL_Log("building LOD Boston: passes=%u tiers=%u/%u/%u overflow=%u errors=%u",
                        draws,s.levels[0],s.levels[1],s.levels[2],s.overflow,island::errors);
            }
#endif
        }
    }
#endif
#ifdef IPAD_BOXES
    if(world && !late && list.size()>1000 && island::boxes::active)
        draw_far_boxes();
#endif
#ifdef IPAD_BO_WORLD
    // Batch the eligible opaque subset first, preserving original ordering
    // for the remaining meshes and the original receiver list for shadows.
    if (world && !late && boston::enabled && !outline_draw::flat_on() &&
        !renderer().submit_locked() && !renderer().instance_colour_on() && !engine_parts().suppress_draw()) {
        auto& l=levels()[&scene][0];
        const auto& eye=renderer().render_camera().position;
        static std::array<std::vector<unsigned>,16> buckets;
        for(auto& batch:buckets)batch.clear();
        for(unsigned i:queue.draws){
            const auto& b=l.baked[i];
            if(!b.material || (l.candidates.movers[i>>5]&(1u<<(i&31))))continue;
            const auto& box=l.bounds[i];
            const float dx=eye[0]-box.centre[0],dy=eye[1]-box.centre[1],dz=eye[2]-box.centre[2];
            const float limit=box.radius+boston::metres*(100.f/2.54f);
            if(dx*dx+dy*dy+dz*dz>limit*limit)buckets[b.bucket].push_back(i);
        }
        ++boston::counts.frames;
        const unsigned before=stats.batches;
        for(auto& batch:buckets)
            for(unsigned i:batch)
                if(boston::draw(*list[i],l.baked[i]))queue.mask[i]=0;
        finish();
        boston::counts.batches+=stats.batches-before;
        std::erase_if(queue.draws,[&](unsigned i){return queue.mask[i]==0;});
    }
#endif

#ifdef IPAD_ISOLATE
    if (island::retained) packet_pass();
#endif
    if (world && !late)
        stats.selectNs += duration_cast<nanoseconds>(steady_clock::now() - start).count();
    ++stats.passes;
    stats.queued += queue.draws.size();
    const auto* commands = world && fastLevel ? levels()[&scene][late].commands.data() : nullptr;
#if defined(IPAD_FACADES) && !defined(IPAD_GAME_LOD)
    namespace a=island::arch;
    namespace inv=island::inventory;
    const unsigned beforeObjects=island::draws;
    const bool inventoryWorld=world && !late && list.size()>500;
    if(inventoryWorld && inv::staticLimit){
        const auto eye=renderer().render_camera().position;
        std::erase_if(queue.draws,[&](unsigned i){
            const auto& movers=levels()[&scene][0].candidates.movers;
            if(!fastLevel || !sparseVisibility || movers.empty() || (movers[i/32]&(1u<<(i%32))))return false;
            auto b=sphere(*list[i]);
            float dist=inv::staticLimit/.0254f+b.radius;
            float x=eye[0]-b.centre[0],y=eye[1]-b.centre[1],z=eye[2]-b.centre[2];
            return x*x+y*y+z*z>dist*dist;
        });
    }
    static unsigned traced=0;
    bool record=inv::traceRoute && world && !late && list.size()>100 && !renderer().current_world_transform();
    if(record){
        const auto& cam=renderer().render_camera();
        SDL_Log("tour eye %u %u %.9g %.9g %.9g %.9g %.9g",inv::traceLeg,unsigned(list.size()),
            cam.position[0],cam.position[1],cam.position[2],cam.backward[0],cam.backward[2]);
    }
    if((inventoryWorld && inv::ids) || (record && list.size()>traced)){
        if(record)traced=list.size();
        if(inv::ids){
            inv::start(unsigned(list.size()));
            const auto& cam=renderer().render_camera();
            SDL_Log("owners axis %.6f %.6f %.6f",cam.backward[0],cam.backward[1],cam.backward[2]);
        }
        auto eye=renderer().render_camera().position;
        SDL_Log("inventory list %u %u %.6f %.6f %.6f",unsigned(list.size()),unsigned(queue.draws.size()),eye[0],eye[1],eye[2]);
        for(unsigned i=0;i<list.size();++i){
            auto& m=*list[i];
            auto b=sphere(m);
            auto mat=m.material();
            auto c=m.centre();
            SDL_Log("meshinfo %u %u %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %d %u %u %d %d",
                i+1,mat?mat->checksum():0,c[0],c[1],c[2],m.radius(),b.centre[0],b.centre[1],b.centre[2],b.radius,
                int(commands && commands[i]),mat?unsigned(mat->pass_count()):0u,
                mat && mat->pass_count()?unsigned(mat->blend_modes()[0]&0xffffff):0u,
                mat?int(mat->depth_bias()):0,int(fastLevel && (levels()[&scene][0].candidates.movers[i>>5]&(1u<<(i&31)))));
        }
    }
    if(inventoryWorld && (!island::cube::active || (island::cube::enabled && !island::soc::ready)) && inv::omit && inv::items.size()==list.size()+1){
        std::erase_if(queue.draws,[](unsigned i){
            const auto& m=inv::items[i+1];
            return m.queued && m.draws && !m.missing && !m.pixels;
        });
    }
    size_t promotedEnd=0;
    if(a::running && world && fastLevel){
        auto& movers=levels()[&scene][late].candidates.movers;
        auto key=2*(a::slot++)+unsigned(late);
        if(a::test==a::flatAll || (!late && (a::test==a::flatOpaque || a::test==a::merged)))
            archPass(queue.draws,list,movers,key);
        if(late && (a::test==a::solidDecals || a::test==a::solidStatic)){
            auto it=std::stable_partition(queue.draws.begin(),queue.draws.end(),[&](unsigned i){
                auto* m=list[i]->material();
                return !(movers[i>>5]&(1u<<(i&31))) && m && m->pass_count() &&
                       (a::test==a::solidStatic || m->depth_bias()) && !m->texture_anim() && (m->blend_modes()[0]&0xffffff);
            });
            promotedEnd=it-queue.draws.begin();
            a::promoted+=promotedEnd;
            a::decal=promotedEnd!=0;
        }
        if(!late && a::test==a::sortedOpaque){
            auto end=std::stable_partition(queue.draws.begin(),queue.draws.end(),[&](unsigned i){
                auto* m=list[i]->material();
                return commands[i] && !(movers[i>>5]&(1u<<(i&31))) && m && m->pass_count()==1 &&
                       !m->depth_bias() && !m->texture_anim() && !(m->blend_modes()[0]&0xffffff);
            });
            std::sort(queue.draws.begin(),end,[&](unsigned x,unsigned y){
                return std::tuple{list[x]->material(),commands[x]->page,commands[x]->range.first} <
                       std::tuple{list[y]->material(),commands[y]->page,commands[y]->range.first};
            });
            a::reordered+=end-queue.draws.begin();
        }
    }
#endif
#ifdef THUG2_STATIC_STRIPS
    const StaticSlice* slices = nullptr;
    if (world && batch_probe::enabled) slices = levels()[&scene][late].strips.slices.data();
#endif
#if defined(IPAD_LAYER_LOD_METRES) && !defined(IPAD_LAYER_LOD_ALL)
    const auto* distant = world && !late ? levels()[&scene][0].distant.data() : nullptr;
#endif
#ifdef IPAD_ORDER_PROBE
    auto& order = order_probe::probe;
    order.begin();
#endif
#ifdef IPAD_HLOD_PROBE
    auto* clusterLevel = world && !late ? &levels()[&scene][0] : nullptr;
    hlod::begin(clusterLevel != nullptr);
#endif
#ifdef IPAD_COMPILED_MATERIAL
    auto* table = world ? &levels()[&scene][late].materials : nullptr;
#endif
    MaterialRef* last = nullptr;
#ifdef IPAD_BAKE_POTENTIAL_PROBE
    auto* probe = world ? &levels()[&scene][late] : nullptr;
#endif
#ifdef IPAD_SECTORS
    auto* sectorLevel=sectors::enabled && commands && !late && !pass.keep ? &levels()[&scene][0] : nullptr;
#endif
    for (size_t j = 0; j < queue.draws.size(); ++j) {
#ifdef IPAD_WALK_GROUP
        if(a::decal && j==promotedEnd){finish();end_objects();a::decal=false;}
        if(packet && !packet->groups.empty() && packet->groups[j]){
            auto& g=*packet->groups[j];
            auto combined=*commands[queue.draws[j]];
            combined.sector=&g.indices;
            if(submit(*list[queue.draws[j]],false,&combined)){
                ++island::walk_cache::grouped;
                island::walk_cache::saved+=g.count-1;
                j+=g.count-1;
                continue;
            }
        }
#endif
#ifdef IPAD_SECTORS
        if (sectorLevel) {
            if (unsigned count=submitSector(*sectorLevel,pass,queue,j)) {
                j+=count-1;
                continue;
            }
        }
#endif
#if defined(IPAD_FACADES) && !defined(IPAD_GAME_LOD)
        if(inventoryWorld && inv::ids){
            finish();end_objects();
            inv::current=queue.draws[j]+1;
            inv::items[inv::current].queued=true;
        }
#endif
        auto& mesh = *list[queue.draws[j]];
#ifdef IPAD_ISOLATE
        if (island::retained && packet_draw(mesh,world)) continue;
#endif
#ifdef IPAD_COMPILED_MATERIAL
        compiled::Scope materialScope(table ? (*table)[queue.draws[j]] : nullptr, &mesh);
#endif
        if (world) {
#ifdef IPAD_BAKE_POTENTIAL_PROBE
            const auto idx = queue.draws[j];
            const auto& record = probe->bakeRecords[idx];
            auto kind = record.kind;
            if (bake::candidate(kind)) {
                if (record.material != mesh.material() ||
                    (probe->candidates.movers[idx >> 5] & (1u << (idx & 31))))
                    kind = bake::changed;
#ifdef IPAD_BAKE_PROXY
                else {
                    const auto* entry = probe->commands[idx];
                    if (proxy_layer(mesh, false, &entry)) {
                        ++stats.submitted;
                        if (residency::active) {
                            ++bake::current.meshes[kind];
                            ++bake::current.migrated;
                        }
                        continue;
                    }
                    kind = bake::changed;
                }
#endif
            }
            if (residency::active) ++bake::current.meshes[kind];
#endif
#ifdef IPAD_ORDER_PROBE
            const unsigned index = queue.draws[j];
            const auto* mat = mesh.material();
            bool sortable = !late && mat && mat->pass_count() && mat->pass_count() <= 4 &&
                !mat->texture_anim() && !mat->depth_bias() && !(mesh.flags() & 0x100) &&
                !(mat->blend_modes()[0] & 0xffffff) &&
                !(levels()[&scene][0].candidates.movers[index >> 5] & (1u << (index & 31)));
            for (unsigned k = 0; sortable && k < mat->pass_count(); ++k)
                sortable = !(mat->pass_flags()[k] & (1 | 2 | 8 | 0x400 | 0x800));
#endif
            if (submit(mesh, late, commands ? commands[queue.draws[j]] : nullptr)) {
#ifdef IPAD_HLOD_PROBE
                if (clusterLevel) {
                    auto i = queue.draws[j];
                    auto* entry = clusterLevel->commands[i];
                    hlod::tag(clusterLevel->clusters,i,entry &&
                        !(clusterLevel->candidates.movers[i>>5] & (1u<<(i&31))) &&
                        clusterLevel->bounds[i] == sphere(mesh),entry ? entry->range.count/3 : 0);
                }
#endif
#ifdef IPAD_ORDER_PROBE
                const auto centre = sphere(mesh).centre;
                order.tag(queue.mask[index],sortable,centre[0],centre[2]);
#endif
                continue;
            }
            finish();
#ifdef IPAD_ORDER_PROBE
            order.interrupt(sortable && mat->pass_count() > 1 && slices && slices[index].page);
#endif
        }
        const MeshRef* next = nullptr;
#ifdef IPAD_BATCH_COMPARE
        if (j + 1 < queue.draws.size())
            next = list[queue.draws[j + 1]];
#endif
        const StaticSlice* slice = nullptr;
#ifdef THUG2_STATIC_STRIPS
        if (slices) slice = &slices[queue.draws[j]];
#endif
        bool simplify = false;
#ifdef IPAD_LAYER_LOD_ALL
        simplify = world && !late;
#elif defined(IPAD_LAYER_LOD_METRES)
        simplify = distant && distant[queue.draws[j]];
#endif
        if (draw_object(mesh, next, slice, simplify)) {
            if (world)
                end_objects(true);
            continue;
        }
        end_objects();
        if (native_only()) {
            trace_fallback(mesh);
            ++stats.blocked;
            continue;
        }
        WORLD_DETAIL(fallback);
        if (mesh.material() != last && !outline_draw::flat_on()) {
            last = mesh.material();
            if (last)
                last->hand_in();
        }
        mesh.render();
    }
    finish();
#ifdef IPAD_HLOD_PROBE
    if (clusterLevel) hlod::finish(clusterLevel->clusters);
#endif
    end_objects();
#if defined(IPAD_FACADES) && !defined(IPAD_GAME_LOD)
    if(inventoryWorld && inv::ids)inv::read();
    a::decal=false;
    island::matprobe::active=island::matprobe::off;
#endif
    if (world) {
        (late ? stats.lateNs : stats.opaqueNs) += duration_cast<nanoseconds>(steady_clock::now() - start).count();
        if (late) {
            stats.lateAccepted += stats.accepted - accepted;
            stats.lateBatches += stats.batches - batches;
        }
    }
#ifdef IPAD_FACADES
#if !defined(IPAD_GAME_LOD)
    const auto beforeShadows=island::draws;
#endif
    if(island::walk_cache::probe!=island::walk_cache::shadowsOff)
#endif
    if ((scene.flags() & 0x100) && !outline_draw::flat_on()) {
        RETINA_TIME(retina::shadow);
        static std::vector<MeshRef*> receivers;
        receivers.clear();
        for (auto i : queue.receivers)
            receivers.push_back(list[i]);
        if (late)
            draw_shadows(&scene, receivers);
        else
            draw_opaque_shadows(&scene, receivers);
    }
#if defined(IPAD_FACADES) && defined(IPAD_RASTER_TEST)
    if(flatPass){raster_test::test=raster_test::normal;raster_test::variant=false;}
#endif
#if defined(IPAD_FACADES) && !defined(IPAD_GAME_LOD)
    if(inv::profilePasses && island::draws!=beforeObjects){
        auto* mat=list.empty()?nullptr:list.front()->material();
        SDL_Log("focus scene %u %u %u %u %u %u %u %u",unsigned(pass.world_geometry),
                unsigned(late),unsigned(list.size()),mat?mat->checksum():0,
                beforeShadows-beforeObjects,island::draws-beforeShadows,unsigned(queue.draws.size()),scene.flags());
    }
#endif
    if (pass.flags & kRenderStats)
        billboard_pool().render(late ? 2 : 1);
}
} // namespace

void draw_scene_passes(SceneRef& scene, const ScenePass& pass)
{
#ifdef IPAD_FACADES
    if(pass.world_geometry && island::seven::current==island::seven::noWorld)return;
#endif
    // post_load runs before the final buffer revisions are known. Compile both
    // passes on the render thread before the first visibility query, including
    // off-camera geometry. Later list edits are handled per pass by collect().
    if (pass.world_geometry && !(pass.flags & kRenderNoCulling) && !levels().contains(&scene)) {
#ifdef IPAD_TEXTURE_PRELOAD
        preload_textures(scene);
#endif
#ifdef IPAD_PREWARM
        warm_materials(scene);
#endif
        build(scene, false);
        build(scene, true);
        preload_geometry();
    }
    if (pass.flags & kRenderOpaque)
        run_pass(scene, pass, false);
#ifdef IPAD_FACADES
    if(pass.world_geometry && island::walk_cache::probe==island::walk_cache::lateOff)return;
#endif
    if ((pass.flags & kRenderTransparent) && (!pass.world_geometry || lateWorld))
        run_pass(scene, pass, true);
}
} // namespace render::mobile
