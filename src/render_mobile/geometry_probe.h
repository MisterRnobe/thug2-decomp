#pragma once
#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

namespace render { struct MeshRef; }
namespace render::mobile::geometry_probe {
struct Mesh {
    unsigned faces{}, used{}, interior{};
    bool fixed{};
};
Mesh inspect(const MeshRef& mesh);

// Preserve every boundary, including duplicated vertices at UV/colour seams.
// A manifold interior edge collapse removes two faces. This is a budget,
// not a guarantee of valid collapses or of a particular screen-space error.
inline Mesh topology(std::span<const uint16_t> strip, unsigned count)
{
    std::vector<uint8_t> flags(count);
    std::vector<uint32_t> edges;
    edges.reserve(strip.size()*3);
    Mesh result{};
    auto edge = [&](unsigned a, unsigned b) {
        edges.push_back((std::min(a,b)<<16) | std::max(a,b));
        flags[a] = 1;
    };
    for (size_t i = 2; i < strip.size(); ++i) {
        auto a = strip[i-2], b = strip[i-1], c = strip[i];
        if (a >= count || b >= count || c >= count) return {};
        if (a == b || b == c || a == c) continue;
        ++result.faces;
        edge(a,b);
        edge(b,c);
        edge(c,a);
    }
    std::sort(edges.begin(),edges.end());
    for (size_t i = 0; i < edges.size();) {
        auto e = edges[i];
        auto first = i++;
        while (i < edges.size() && edges[i] == e) ++i;
        if (i-first != 2) flags[e>>16] = flags[e&65535] = 2;
    }
    for (auto v : flags) {
        result.used += v != 0;
        result.interior += v == 1;
    }
    return result;
}
struct Range {
    unsigned meshes{}, faces{}, vertices{}, interior{}, removable{}, dense{}, tiny{}, tinyFaces{};
};
struct Frame {
    unsigned visible{}, missing{}, faces{}, vertices{}, fixedFaces{};
    Range ranges[3]{};
    void add(const Mesh& mesh, bool opaqueStatic, float depth, float radius)
    {
        ++visible;
        if (!mesh.faces) { ++missing; return; }
        faces += mesh.faces;
        vertices += mesh.used;
        if (!opaqueStatic || !mesh.fixed) return;
        fixedFaces += mesh.faces;
        for (unsigned i = 0; i < 3; ++i) {
            if (!(depth * .0254f > 15.f + 10.f*i)) break;
            auto& r = ranges[i];
            ++r.meshes;
            r.faces += mesh.faces;
            r.vertices += mesh.used;
            r.interior += mesh.interior;
            r.removable += std::min(mesh.faces,2*mesh.interior);
            if (mesh.faces >= 64) r.dense += mesh.faces;
            if (radius > 0 && radius < .01f*depth) {
                ++r.tiny;
                r.tinyFaces += mesh.faces;
            }
        }
    }
};
inline Frame current{};
}
