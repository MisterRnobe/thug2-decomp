#pragma once
#ifdef IPAD_HLOD_PROBE
#include "gles/residency_probe.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <vector>

namespace render::mobile::hlod {
// One hypothetical proxy per cell and compatible alpha/cull state. Keep
// membership fixed at level load, even if a script later hides a member.
struct Counts {
    unsigned groups{}, meshes{}, faces{}, removed{}, partialGroups{}, partialRemoved{};
};
struct Frame {
    unsigned draws{};
    Counts counts[6]{};
};
inline Frame current{};
struct Cell {
    unsigned total{}, visible{}, faces{};
    float nearest{};
};
struct Grid {
    using Key = std::array<int,4>;
    std::map<Key,unsigned> ids;
    std::vector<unsigned> membership;
    std::vector<Cell> cells;
    std::vector<unsigned> touched;
    void start(unsigned n)
    {
        ids.clear();
        membership.assign(n,0);
        cells.assign(1,{});
        touched.clear();
    }
    void add(unsigned i, const std::array<float,3>& centre, int state, int metres)
    {
        Key key{0,0,0,state};
        for (int j = 0; j < 3; ++j) {
            const float p = centre[j]*.0254f/metres;
            if (!(std::abs(p)<1000000.f)) return;
            key[j] = int(std::floor(p));
        }
        auto [it, fresh] = ids.emplace(key,unsigned(cells.size()));
        if (fresh) cells.emplace_back();
        membership[i] = it->second;
        ++cells[it->second].total;
    }
    void note(unsigned index, float depth, unsigned faces)
    {
        unsigned id = membership[index];
        if (!id || cells[id].total < 2) return;
        auto& c = cells[id];
        if (!c.visible) {
            touched.push_back(id);
            c.nearest = depth;
        }
        ++c.visible;
        c.nearest = std::min(c.nearest,depth);
        c.faces += faces;
    }
    void evaluate(Counts* out, const std::vector<unsigned>& stream)
    {
        // Bit pairs: complete group, visible subset. An existing draw goes
        // away only if every one of its members can be replaced.
        unsigned mask = 63;
        for (auto index : stream) {
            if (index == ~0u) {
                for (unsigned j=0; j<3; ++j) {
                    out[j].removed += (mask >> (2*j)) & 1;
                    out[j].partialRemoved += (mask >> (2*j+1)) & 1;
                }
                mask = 63;
                continue;
            }
            if (!mask) continue;
            const auto& c = cells[membership[index]];
            unsigned bits = 0;
            if (c.visible >= 2)
                for (unsigned j=0; j<3 && c.nearest > 15.f+10.f*j; ++j)
                    bits |= (c.visible == c.total ? 3u : 2u) << (2*j);
            mask &= bits;
        }
        for (auto id : touched) {
            auto& c = cells[id];
            if (c.visible >= 2) {
                for (unsigned j=0; j<3 && c.nearest > 15.f+10.f*j; ++j) {
                    ++out[j].partialGroups;
                    if (c.visible != c.total) continue;
                    ++out[j].groups;
                    out[j].meshes += c.visible;
                    out[j].faces += c.faces;
                }
            }
            c.visible = c.faces = 0;
        }
        touched.clear();
    }
};
struct Level {
    Grid grids[2];
    std::vector<float> depths;
    void start(unsigned n)
    {
        depths.resize(n);
        for (auto& g : grids) g.start(n);
    }
};
inline std::vector<unsigned> stream;
inline bool recording{};
inline void begin(bool enabled)
{
    stream.clear();
    recording = enabled && residency::active;
}
inline void tag(Level& level, unsigned i, bool valid, unsigned faces)
{
    if (!recording) return;
    stream.push_back(i);
    for (auto& g : level.grids)
        g.note(i,valid ? level.depths[i] : 0.f,faces);
}
inline void draw()
{
    if (residency::active) ++current.draws;
    if (recording) stream.push_back(~0u);
}
inline void finish(Level& level)
{
    if (!recording) return;
    for (unsigned j=0; j<2; ++j) level.grids[j].evaluate(current.counts+3*j,stream);
    recording = false;
}
}
#endif
