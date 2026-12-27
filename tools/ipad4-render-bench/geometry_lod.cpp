// Audit source LODs before attempting to select alternate index buffers.
#include "formats/scene_format.h"
#include "render_mobile/geometry_probe.h"
#include <cassert>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace sf = scene_format;
using render::mobile::geometry_probe::topology;

static void check()
{
    const uint16_t quad[]{0,1,2,3};
    auto q = topology(quad,4);
    assert(q.faces == 2 && q.used == 4 && q.interior == 0);
    assert(!topology(quad,3).faces);
    // A fan of four triangles with degenerate connectors and an unused vertex.
    const uint16_t fan[]{1,2,0,3,3,3,4,0,1};
    auto f = topology(fan,6);
    assert(f.faces == 4 && f.used == 5 && f.interior == 1);
    f.fixed = true;
    render::mobile::geometry_probe::Frame frame{};
    frame.add(f,true,1200,5);
    frame.add(f,false,2000,5);
    assert(frame.fixedFaces == 4 && frame.faces == 8 && frame.ranges[0].removable == 2 &&
           frame.ranges[1].tiny == 1 && !frame.ranges[2].meshes);
}

static void audit(const char* path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error(path);
    std::vector<uint8_t> data{std::istreambuf_iterator<char>(file), {}};
    sf::MemoryStream in(data.data(), data.size());
    in.skip(sf::kHeaderSize);
    for (auto n = sf::take<uint32_t>(in); n; --n) {
        sf::Material material{};
        if (!sf::read_material(in, &material)) throw std::runtime_error("bad material");
    }
    unsigned count = 0, levels = 0, alt = 0, vertices = 0, triangles = 0, dense = 0, interior = 0;
    for (auto n = sf::take<uint32_t>(in); n; --n) {
        sf::Sector s{};
        if (!sf::read_sector(in, &s)) throw std::runtime_error("bad sector");
        for (unsigned i = 0; i < s.mesh_count; ++i) {
            sf::SectorMesh mesh{};
            sf::MeshBody body;
            if (!sf::read_sector_mesh(in, &mesh) || !sf::read_mesh_body(in, &body))
                throw std::runtime_error("bad mesh");
            ++count;
            levels += body.level_count > 1;
            alt += std::any_of(body.index_counts.begin()+1, body.index_counts.end(),
                               [](unsigned size) { return size >= 3; });
            vertices += body.vertex_count;
            const auto& strip = body.indices[0];
            const auto stats = topology(strip,body.vertex_count);
            const auto faces = stats.faces;
            interior += stats.interior;
            triangles += faces;
            if (faces >= 64) dense += faces;
        }
    }
    if (!in.ok()) throw std::runtime_error("truncated scene");
    std::printf("%s meshes=%u multi_level=%u alternate=%u vertices=%u triangles=%u faces_in_64plus=%u interior=%u\n",
                path,count,levels,alt,vertices,triangles,dense,interior);
}

int main(int argc, char** argv) try {
    check();
    for (int i = 1; i < argc; ++i) audit(argv[i]);
    return argc < 2;
} catch (const std::exception& e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
