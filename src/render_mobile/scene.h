#pragma once
#include "geometry.h"
#ifdef IPAD_SIZE_PROBE
#include "size_probe.h"
#endif
#include <unordered_map>

namespace render { struct MeshRef; }
namespace render::mobile {
#ifdef IPAD_WORLD_ATLAS
namespace world_atlas { struct Binding; }
#endif
struct Source {
    uint64_t vertices, indices;
    unsigned offset, format, count, stripLength, stride;
    bool operator==(const Source&) const = default;
};
// The caller owns visibility and draw order. Only consecutive compatible
// ranges may share a draw, including across hidden pieces of geometry.
class Scene {
public:
    struct Entry {
        Source source;
        unsigned page;
        Range range;
#if defined(IPAD_SECTORS) || defined(IPAD_WALK_GROUP)
        const std::vector<uint16_t>* sector{};
#endif
#ifdef IPAD_WORLD_ATLAS
        mutable const world_atlas::Binding* atlasBinding{};
        mutable uintptr_t atlasKey{};
#endif
#ifdef IPAD_SIZE_PROBE
        size_probe::Box box;
#endif
    };
private:
#ifdef IPAD_SIZE_PROBE
    size_probe::Projection projection{};
    float largest{};
#endif
    Backend& backend;
    std::unordered_map<uintptr_t, Entry> entries;
    std::vector<Page> pages;
#ifdef IPAD_WORLD_ATLAS
    unsigned normalPages{};
#endif
    std::vector<uint16_t> visible;
#ifdef IPAD_RING_EBO
    struct Batch { unsigned page; Material material; Range range; };
    std::vector<Batch> batches;
    unsigned firstIndex{};
#endif
    Range contiguous{};
    unsigned current{};
    Material material{};
    bool active{}, preloaded{};
    void flush();

public:
    explicit Scene(Backend& driver) : backend(driver) {}
    bool drawing() const { return active; }
    bool prepare(uintptr_t id, const Source& source, const MeshView& mesh, const Entry** prepared = nullptr);
    bool submit(uintptr_t id, const Source& source, const MeshView& mesh, const Material& surface, const View& view);
    bool enqueue(const Entry& entry, const Material& surface, const View& view);
#ifdef IPAD_WORLD_ATLAS
    std::span<Vertex> append_atlas(const MeshView&, const Source&, Entry&);
#endif
#if defined(IPAD_SECTORS) || defined(IPAD_WALK_GROUP)
    std::span<const uint16_t> indices(const Entry& e) const {
        return std::span<const uint16_t>(pages[e.page].indices).subspan(e.range.first,e.range.count);
    }
#endif
#ifdef IPAD_BO_WORLD
    bool import_triangles(std::span<const Vertex> input,Entry& entry)
    {
        if (input.empty() || input.size()%3 || input.size()>Page::capacity) return false;
        if (pages.empty() || input.size()>Page::capacity-pages.back().vertex_count()) {
            if (pages.size()>=8) return false;
            pages.emplace_back();
        }
        auto& p=pages.back();
        entry.page=unsigned(pages.size()-1);
        entry.range={unsigned(p.indices.size()),unsigned(input.size())};
        const unsigned base=p.vertex_count();
        p.vertices.insert(p.vertices.end(),input.begin(),input.end());
        for(unsigned i=0;i<input.size();++i)p.indices.push_back(uint16_t(base+i));
        return true;
    }
#endif
    void preload();
    void finish();
    void reset();
};
#ifdef IPAD_BAKE_PROXY
bool proxy_layer(const MeshRef& mesh, bool loading, const Scene::Entry** entry);
#endif
uintptr_t prepare(const MeshRef& mesh, bool late, const Scene::Entry** entry);
bool submit(const MeshRef& mesh, bool late, const Scene::Entry* entry);
} // namespace render::mobile
