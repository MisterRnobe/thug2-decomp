#pragma once
#include "visibility.h"
#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace render::mobile::pvs {
// Diagnostic, little-endian v1. A set bit means PROVEN HIDDEN. Missing
// records, cells or disabled occluders must never cause a rejection.
using Point = std::array<float,3>;
struct Quad {
    uint32_t name;
    std::array<Point,4> corners;
};
struct Header {
    uint32_t magic = 0x31535650;
    uint32_t meshes{}, quads{};
    Point origin{};
    std::array<uint32_t,3> dims{};
    uint32_t checksum{};
};
static_assert(sizeof(Header)==40 && sizeof(Quad)==52 && sizeof(Bounds)==16);
constexpr Point step{630,315,630}; // game inches, approximately 16 x 8 x 16 m
inline uint32_t hash(uint32_t h, const void* data, size_t size)
{
    auto* p = static_cast<const uint8_t*>(data);
    while (size--) h = (h ^ *p++) * 16777619u;
    return h;
}
struct Table {
    Header header;
    std::vector<Bounds> bounds;
    std::vector<Quad> walls;
    std::vector<uint32_t> bits;
    unsigned words() const { return (header.meshes+31)/32; }
    unsigned cells() const { return header.dims[0]*header.dims[1]*header.dims[2]; }
    uint32_t digest() const
    {
        auto h = hash(2166136261u,&header,offsetof(Header,checksum));
        h = hash(h,bounds.data(),bounds.size()*sizeof(Bounds));
        h = hash(h,walls.data(),walls.size()*sizeof(Quad));
        return hash(h,bits.data(),bits.size()*4);
    }
    bool read(FILE* file)
    {
        Header h{};
        if (!file || !std::fread(&h,sizeof(h),1,file) || h.magic != Header{}.magic ||
            !h.meshes || h.meshes > 65535 || !h.quads || h.quads > 512) return false;
        uint64_t n = (h.meshes+31)/32;
        for (int j=0; j<3; ++j) {
            if (!std::isfinite(h.origin[j]) || !h.dims[j] || h.dims[j]>512) return false;
            n *= h.dims[j];
        }
        if (n > 8*1024*1024) return false;
        Table t;
        t.header = h;
        t.bounds.resize(h.meshes);
        t.walls.resize(h.quads);
        t.bits.resize(size_t(n));
        if (std::fread(t.bounds.data(),sizeof(Bounds),h.meshes,file)!=h.meshes ||
            std::fread(t.walls.data(),sizeof(Quad),h.quads,file)!=h.quads ||
            std::fread(t.bits.data(),4,size_t(n),file)!=n ||
            std::fgetc(file)!=EOF || std::ferror(file) || h.checksum!=t.digest()) return false;
        for (auto& b : t.bounds)
            if (!(b.radius>0 && std::isfinite(b.radius)) ||
                !std::all_of(b.centre.begin(),b.centre.end(),[](float f){return std::isfinite(f);})) return false;
        if (!std::is_sorted(t.bounds.begin(),t.bounds.end(),less)) return false;
        *this = std::move(t);
        return true;
    }
    int cell(const Point& camera) const
    {
        unsigned id = 0;
        for (int j=2; j>=0; --j) {
            double p = (double(camera[j])-header.origin[j])/step[j];
            if (!(p>=0 && p<header.dims[j])) return -1;
            id = id*header.dims[j]+unsigned(p);
        }
        return int(id);
    }
    // The engine reorders meshes by pass. Index by the exact source sphere,
    // never by position in a scene file or by a sector's ordinal.
    std::vector<int> mapping(std::span<const Bounds> live) const
    {
        std::vector<int> result;
        result.reserve(live.size());
        for (auto& b : live) {
            auto it = std::lower_bound(bounds.begin(),bounds.end(),b,less);
            result.push_back(it!=bounds.end() && *it==b ? int(it-bounds.begin()) : -1);
        }
        return result;
    }
    static bool less(const Bounds& a, const Bounds& b)
    {
        return a.centre==b.centre ? a.radius<b.radius : a.centre<b.centre;
    }
    void remap(int cellId, std::span<const int> ids, std::vector<uint32_t>& mask) const
    {
        mask.assign((ids.size()+31)/32,0);
        if (cellId<0 || unsigned(cellId)>=cells()) return;
        auto row = bits.data()+cellId*words();
        for (unsigned i=0; i<ids.size(); ++i) {
            unsigned k = ids[i];
            if (k<header.meshes && (row[k/32] & (1u<<(k%32)))) mask[i/32] |= 1u<<(i%32);
        }
    }
};

struct Filter {
    Table table;
    std::vector<int> ids;
    std::vector<uint32_t> mask;
    int previous{-1};
    unsigned samples{}, hits{}, rejected{}, candidates{};
    void bind(std::span<const Bounds> bounds)
    {
        previous = -1;
        ids = table.mapping(bounds);
        mask.clear();
    }
    template<class Polys>
    bool ready(const Polys& polys) const
    {
        if (table.walls.empty() || polys.size()<table.walls.size()) return false;
        for (auto& q : table.walls) {
            bool found = false;
            for (auto& p : polys) {
                if (p.checksum!=q.name || !p.enabled) continue;
                bool same = true;
                for (int j=0; j<4; ++j)
                    same &= std::equal(q.corners[j].begin(),q.corners[j].end(),p.corners[j].begin());
                if (same) { found = true; break; }
            }
            if (!found) return false;
        }
        return true;
    }
    unsigned apply(const Point& camera, std::span<uint32_t> words, std::span<const uint32_t> movers,
                   std::span<unsigned char> selection)
    {
        int id = table.cell(camera);
        if (id<0 || selection.size()!=ids.size() || words.size()!=(ids.size()+31)/32 || words.size()!=movers.size()) return 0;
        if (previous!=id) {
            table.remap(id,ids,mask);
            previous=id;
        }
        ++hits;
        unsigned cut=0;
        for (unsigned j=0;j<words.size();++j) {
            auto removed = words[j] & mask[j] & ~movers[j];
            cut += std::popcount(removed);
            words[j] &= ~removed;
            // PassQueue::opaque iterates the precomputed order and also reads
            // the mask of meshes skipped by the sparse traversal.
            for (; removed; removed &= removed-1)
                selection[32*j+std::countr_zero(removed)] = 0;
        }
        return cut;
    }
};
}
