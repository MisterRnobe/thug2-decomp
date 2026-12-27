#include "formats/scene_format.h"
#include "render_mobile/position16.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
namespace sf = scene_format;
int main(int argc, char** argv) {
    for (int a=1; a<argc; ++a) {
        std::ifstream file(argv[a],std::ios::binary);
        if (!file) return 1;
        std::vector<uint8_t> data{std::istreambuf_iterator<char>(file),{}};
        sf::MemoryStream in(data.data(), data.size());
        in.skip(sf::kHeaderSize);
        for (auto n=sf::take<uint32_t>(in); n; --n) {
            sf::Material mat{};
            if (!sf::read_material(in,&mat)) throw std::runtime_error("invalid material");
        }
        float extent=0;
        std::vector<std::array<float,3>> positions;
        for (auto n=sf::take<uint32_t>(in); n; --n) {
            sf::Sector s{};
            if (!sf::read_sector(in,&s)) throw std::runtime_error("invalid sector");
            for (unsigned i=0;i<s.mesh_count;++i) {
                sf::SectorMesh m{};
                sf::MeshBody b;
                if (!sf::read_sector_mesh(in,&m) || !sf::read_mesh_body(in,&b)) throw std::runtime_error("invalid mesh");
                if (b.stride<12 || (b.vertex_types[0]&14)!=2 || !b.scaled.empty() || b.vertex_buffer_count!=1) continue;
                if (b.vertices.size()<size_t(b.vertex_count)*b.stride) throw std::runtime_error("short vertex data");
                for(unsigned j=0;j<b.vertex_count;++j) {
                    auto& p = positions.emplace_back();
                    std::memcpy(p.data(),b.vertices.data()+j*b.stride,12);
                    for(float v:p) extent=std::max(extent,std::abs(v));
                }
            }
        }
        if (!in.ok() || positions.empty()) return 2;
        std::printf("%s count=%zu extent=%.1f\n",argv[a],positions.size(),extent);
        unsigned offGrid=0, odd=0;
        for (auto& p:positions) for(float x:p) {
            offGrid += x*16.f != std::trunc(x*16.f);
            odd += x*8.f != std::trunc(x*8.f);
        }
        std::printf("off_1_16_grid=%u off_1_8_grid=%u\n",offGrid,odd);
        for(int scale : {1,2,4,8,16}) {
            unsigned overflow=0;
            double sum=0, worst=0;
            for(auto& p:positions) {
                double d2=0;
                if (scale==16) {
                    render::mobile::Vertex v{{p[0],p[1],p[2]},0,{}};
                    render::mobile::position16::Packed packed{};
                    if(!render::mobile::position16::encode(v,packed)) { ++overflow; continue; }
                    d2=render::mobile::position16::error2(v,packed);
                    sum+=d2;
                    worst=std::max(worst,d2);
                    continue;
                }
                bool ok=true;
                for(float v:p) {
                    const double q=std::round(v*scale);
                    ok &= q>=-32768 && q<=32767;
                    const double d=v-q/scale;
                    d2+=d*d;
                }
                if (!ok) { ++overflow; continue; }
                sum+=d2;
                worst=std::max(worst,d2);
            }
            std::printf("scale=%d overflow=%u rms_mm=%.3f max_mm=%.3f\n",scale,overflow,
                        std::sqrt(sum/(positions.size()-overflow))*25.4,std::sqrt(worst)*25.4);
        }
    }
}
