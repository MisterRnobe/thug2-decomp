#pragma once
#ifdef IPAD_COMPILED_MATERIAL
#include "layers.h"
#include "jump_trace.h"
#include <unordered_map>
#include <vector>

namespace render::mobile::compiled {
struct Entry {
    const void* material{};
    unsigned tick{}, count{};
    bool layered{}, late{}, near{}, animated{};
    Material surface{};
    Layers layers{};
};
inline unsigned requests{}, hits{}, animatedHits{}, checks{}, errors{}, fills{}, animatedFills{};
struct Table {
    std::vector<unsigned> indices;
    std::vector<Entry> entries;
    template<class List>
    void build(const List& meshes)
    {
        indices.clear();
        entries.clear();
        indices.reserve(meshes.size());
        std::unordered_map<const void*,unsigned> ids;
        for (auto* mesh : meshes) {
            const auto* mat = mesh->material();
            auto [it, fresh] = ids.try_emplace(mat, unsigned(entries.size()));
            if (fresh) entries.push_back(Entry{mat});
            indices.push_back(it->second);
        }
    }
    Entry* operator[](unsigned i) { return &entries[indices[i]]; }
};
// Restrict reuse to the current world mesh, never to loading, nested objects or UI.
inline Entry* current{};
inline const void* currentMesh{};
struct Scope {
    Entry* old = current;
    const void* oldMesh = currentMesh;
    Scope(Entry* entry, const void* mesh) { current = entry; currentMesh = mesh; }
    ~Scope() { current = old; currentMesh = oldMesh; }
};
}
#endif
