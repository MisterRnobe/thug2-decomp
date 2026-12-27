#pragma once
#include <cstdint>
namespace render {
struct MeshRef;
struct SceneRef;
struct ScenePass;
struct GpuTexture;
struct GpuIndexBuffer;
namespace mobile {
inline bool requested = true, enabled = true;
// Touch overlay comparison. Reset to the complete world on every launch.
inline bool lateWorld = true;
bool native_only();
struct Stats {
    // Count actual world GL submissions after batching, independently of mesh counts.
    unsigned issued{};
    unsigned uploads{}, uploadVertices{}, deferred{};
    unsigned blocked{}, queued{}, passes{};
    unsigned submitted{}, accepted{}, batches{}, compiled{}, total{}, candidates{}, visible{}, nodes{};
    unsigned objects{}, skins{}, skinVertices{}, rigid{}, multi{}, animated{}, bias{}, other{}, direct{}, directSkin{},
        layered{}, solid{}, shadows{}, glyphs{}, sprites{};
    unsigned particleQuads{}, fallbackQuads{}, effects{}, trails{}, switches{}, allocations{};
    uint64_t opaqueNs{}, selectNs{}, lateNs{};
    unsigned lateTotal{}, lateCandidates{}, lateVisible{}, lateAccepted{}, lateBatches{};
};
inline Stats stats;
void preload_geometry();
#ifdef IPAD_TEXTURE_PRELOAD
void preload_textures(SceneRef&);
#endif
#ifdef IPAD_PREWARM
void warm_materials(SceneRef&);
#endif
void draw_scene_passes(SceneRef&, const ScenePass&);
void clear_levels();
// Call on every mutation of a level mesh sphere, including in-place transforms.
void bounds_changed(const MeshRef* mesh);
void trace_fallback(const MeshRef& mesh);
bool draw_billboard(const uint8_t* vertices, unsigned count, unsigned stride, unsigned format,
                    const GpuIndexBuffer* indices, unsigned triangles);
struct StaticSlice;
bool draw_object(const MeshRef& mesh, const MeshRef* next, const StaticSlice* slice = nullptr, bool simplify = false);
void end_objects(bool keepLayers = false);
bool draw_shadow(GpuTexture* texture, const void* vertices, unsigned count);
void finish();
void reset();
} // namespace mobile
} // namespace render
