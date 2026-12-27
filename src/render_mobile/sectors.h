#pragma once
#include "scene.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>

namespace render::mobile::sectors {
inline bool enabled{};
inline struct Counts {
    unsigned groups{}, saved{}, extra{}, draws{}, faces{}, rejected{};
} counts;
using Cell = std::array<int,3>;
inline bool locate(const std::array<float,3>& centre, unsigned metres, Cell& result) {
    if (!metres) return false;
    for (unsigned i=0;i<3;i++) {
        const float x=centre[i]*.0254f/metres;
        if (!(x>=-1000000 && x<=1000000)) return false;
        result[i]=int(std::floor(x));
    }
    return true;
}
struct Member {
    unsigned index;
    Source source;
    unsigned faces;
};
struct Group {
    std::vector<Member> members;
    std::vector<uint16_t> indices;
    uintptr_t material{};
};
struct Plan {
    std::vector<unsigned> order, membership;
    std::vector<Group> groups;
};
struct Key {
    uintptr_t texture{}, material{};
    unsigned page{};
    Cell cell{};
    auto operator<=>(const Key&) const = default;
};
// The sorted queue visits one depth bucket at a time. Never skip a member
// that belongs to a different bucket or precedes the representative.
inline unsigned selection(const Group& group, std::span<const unsigned char> mask,
                          unsigned first, unsigned& extra) {
    unsigned selected=0, visible=0;
    extra=0;
    for (auto& m : group.members) {
        if (!mask[m.index]) { extra+=m.faces; continue; }
        if (mask[m.index]!=mask[first] || (!selected && first!=m.index)) return 0;
        ++selected;
        visible+=m.faces;
    }
    return selected>=2 && extra<=visible/2 ? selected : 0;
}
void append(Group&,const Scene::Entry&,unsigned);
bool valid(const MeshRef&,const Source&);
}
