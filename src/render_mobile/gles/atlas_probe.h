#pragma once
#ifdef IPAD_ATLAS_PROBE
#include "render_mobile/geometry.h"
#include "residency_probe.h"
#include <unordered_map>

namespace render::mobile::atlas {
// First-fit shelves in upload order. Reserve two extra texels per edge.
struct Layout {
    struct Shelf { unsigned free, height; };
    struct Page { unsigned free; std::vector<Shelf> shelves; };
    unsigned side;
    std::vector<Page> pages{};
    unsigned place(unsigned w, unsigned h)
    {
        w += 4;
        h += 4;
        for (unsigned i = 0; i < pages.size(); ++i) {
            auto& page = pages[i];
            for (auto& shelf : page.shelves) {
                if (shelf.free >= w && shelf.height >= h) {
                    shelf.free -= w;
                    return i;
                }
            }
            if (page.free >= h) {
                page.free -= h;
                page.shelves.push_back({side-w,h});
                return i;
            }
        }
        pages.push_back({side-h,{{side-w,h}}});
        return unsigned(pages.size()-1);
    }
};
struct Placement { unsigned small, large; };
struct Frame {
    unsigned draws{}, baked{}, adjacent{}, compatible{}, small{}, large{}, continuous{};
};
inline Frame current{};
inline struct Probe {
    Layout small{1024}, large{2048};
    std::unordered_map<uintptr_t,Placement> locations;
    const Placement* previous{};
    Material last{};
    unsigned lastPage{};
    Range range{};
    void add(uintptr_t texture, unsigned w, unsigned h)
    {
        locations.emplace(texture,Placement{small.place(w,h),large.place(w,h)});
    }
    void draw(unsigned page, Material m, Range r)
    {
        if (!residency::active) return;
        ++current.draws;
        auto it = locations.find(m.texture);
        if (it == locations.end()) {
            previous = nullptr;
            return;
        }
        ++current.baked;
        const auto& p = it->second;
        m.texture = 0;
        if (previous && lastPage == page) {
            ++current.adjacent;
            if (last == m) {
                ++current.compatible;
                current.small += previous->small == p.small;
                current.large += previous->large == p.large;
                current.continuous += r.count && range.count && range.first+range.count == r.first;
            }
        }
        previous = &p;
        last = m;
        lastPage = page;
        range = r;
    }
} probe;
}
#endif
