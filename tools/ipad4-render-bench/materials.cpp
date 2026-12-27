// Offline upper bounds from scene records. No visibility or gameplay filtering.
#include "formats/scene_format.h"
#include "formats/texture_format.h"
#include "engine/gfx/gpu.h"
#include "engine/gfx/texel_decode.h"
#include <algorithm>
#include <string>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <unordered_map>

namespace sf = scene_format;
// Only fixed, fully opaque DXT base images can be counted without observing
// runtime animation or guessing the alpha of textures from other dictionaries.
static bool read_opacity(std::string path, std::unordered_map<unsigned, bool>& opacity)
{
    if (!path.ends_with(".scn.xbx")) return false;
    path.replace(path.size()-8, 8, ".tex.xbx");
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    std::vector<uint8_t> bytes(std::istreambuf_iterator<char>{input}, {});
    util::ByteReader reader(bytes);
    texture_format::DictionaryHeader dict;
    if (!texture_format::read_dictionary_header(reader, &dict)) return false;
    for (int i = 0; i < dict.count; ++i) {
        texture_format::TextureHeader h;
        if (!texture_format::read_texture_header(reader, &h) || !reader.skip(h.palette_size)) return false;
        for (unsigned level = 0; level < h.levels; ++level) {
            uint32_t size;
            const uint8_t* src;
            if (!texture_format::read_level(reader, &src, &size)) return false;
            if (level || (h.compression != 1 && h.compression != 2 && h.compression != 5)) continue;
            if (!h.width || !h.height || h.width > 4096 || h.height > 4096) return false;
            using namespace render::gpu_value;
            const auto format = h.compression == 5 ? kFormatDxt5 : kFormatDxt1;
            const unsigned pitch = ((h.width + 3)/4) * (format == kFormatDxt1 ? 8 : 16);
            render::texel::Image rgba;
            if (!render::texel::decode(format, h.width, h.height, {src,size}, pitch, &rgba)) return false;
            opacity[h.checksum] = std::all_of(rgba.texels.begin(), rgba.texels.end(),
                                               [](const auto& pixel){ return pixel[3] == 255; });
        }
    }
    return true;
}

int main(int argc, char** argv)
{
    for (int file = 1; file < argc; ++file) {
        std::ifstream input(argv[file], std::ios::binary);
        if (!input) return 1;
        std::vector<char> bytes(std::istreambuf_iterator<char>{input}, {});
        std::unordered_map<unsigned, bool> opacity;
        if (!read_opacity(argv[file], opacity)) return 6;
        unsigned opaqueBase = 0, unknown = 0;
        sf::MemoryStream in(bytes.data(), bytes.size());
        in.skip(sf::kHeaderSize);
        std::unordered_map<unsigned, sf::Material> materials;
        for (auto n = sf::take<uint32_t>(in); n; --n) {
            sf::Material m{};
            if (!sf::read_material(in, &m)) return 2;
            materials[m.checksum] = std::move(m);
        }
        unsigned meshes = 0, multi = 0, cutoff = 0, textureAlpha = 0, fixed = 0, mixedWrap = 0;
        for (auto n = sf::take<uint32_t>(in); n; --n) {
            sf::Sector s{};
            if (!sf::read_sector(in, &s)) return 3;
            for (unsigned j = 0; j < s.mesh_count; ++j) {
                sf::SectorMesh h{};
                sf::MeshBody body;
                if (!sf::read_sector_mesh(in, &h) || !sf::read_mesh_body(in, &body)) return 4;
                ++meshes;
                const auto& m = materials.at(h.material);
                if (m.pass_count < 2) continue;
                ++multi;
                if (m.alpha_ref) {
                    ++cutoff;
                    const auto& base = m.passes[0];
                    if (base.flags & 0x1000) {
                        ++textureAlpha;
                        auto it = opacity.find(base.texture);
                        if (!base.texture_keys.empty() || it == opacity.end()) ++unknown;
                        else if (it->second) ++opaqueBase;
                    }
                }
                bool hasFixed = false, conflict = false;
                for (unsigned i = 1; i < m.pass_count; ++i) {
                    const auto& p = m.passes[i];
                    unsigned mode = p.blend_mode & 0xffffff;
                    hasFixed |= mode == 8 || mode == 10;
                    for (unsigned k = 0; k < i; ++k) {
                        const auto& q = m.passes[k];
                        if (p.texture && p.texture == q.texture &&
                            ((p.address_u == 0) != (q.address_u == 0) ||
                             (p.address_v == 0) != (q.address_v == 0))) conflict = true;
                    }
                }
                fixed += hasFixed;
                mixedWrap += conflict;
            }
        }
        if (!in.ok()) return 5;
        std::printf("%s meshes=%u multi=%u cutoff=%u textureAlpha=%u fixed=%u mixedWrap=%u opaqueBase=%u unknown=%u\n",
                    argv[file], meshes, multi, cutoff, textureAlpha, fixed, mixedWrap, opaqueBase, unknown);
    }
}
