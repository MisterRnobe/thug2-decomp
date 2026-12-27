#pragma once
#include <bit>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace render {
struct MeshRef;
namespace mobile {


#ifdef IPAD_VISIBILITY_COMPARE
inline bool sparseVisibility{}, verifyVisibility{};
inline unsigned visibilityChecks{}, visibilityErrors{};
#else
static constexpr bool sparseVisibility = true;
#endif

// Each level pass owns its index space. Preserve every occurrence of a
// shared mesh and keep movers eligible even when their old BVH leaf is hidden.
struct Candidates {
    std::unordered_multimap<const MeshRef*, unsigned> indices;
    std::vector<uint32_t> movers, words;

    template<class List>
    void build(const List& list)
    {
        indices.clear();
        indices.reserve(list.size());
        for (unsigned i = 0; i < list.size(); ++i)
            indices.emplace(list[i], i);
        movers.assign((list.size()+31)/32, 0);
        words.resize(movers.size());
    }
    void changed(const MeshRef* mesh)
    {
        auto [it, end] = indices.equal_range(mesh);
        for (; it != end; ++it)
            movers[it->second >> 5] |= uint32_t{1} << (it->second & 31);
    }
    void start() { words = movers; }
    void mark(unsigned i) { words[i >> 5] |= uint32_t{1} << (i & 31); }
    bool contains(unsigned i) const { return (words[i >> 5] >> (i & 31)) & 1u; }
    template<class Visit>
    void each(Visit visit) const
    {
        for (unsigned w = 0; w < words.size(); ++w)
            for (auto bits = words[w]; bits; bits &= bits - 1)
                visit(w * 32 + std::countr_zero(bits));
    }
};
}
}
