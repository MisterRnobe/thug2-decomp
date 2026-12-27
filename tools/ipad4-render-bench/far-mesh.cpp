#include "formats/scene_format.h"
#include <fstream>
#include <cstdio>
#include <map>
#include <stdexcept>
namespace sf=scene_format;
int main(int argc,char** argv){
    if(argc!=2) return 1;
    std::ifstream file(argv[1],std::ios::binary);
    std::vector<uint8_t> data{std::istreambuf_iterator<char>(file),{}};
    sf::MemoryStream in(data.data(), data.size());
    in.skip(sf::kHeaderSize);
    std::map<unsigned,sf::Material> materials;
    for (auto n=sf::take<uint32_t>(in); n; --n) {
        sf::Material m{};
        if (!sf::read_material(in,&m)) throw std::runtime_error("bad material");
        materials[m.checksum]=std::move(m);
    }
    puts("sector,material,texture,x,y,z,radius,passes,sort,blend,alpha,bias,faces,width,height,depth,x0,y0,z0,x1,y1,z1");
    for (auto n=sf::take<uint32_t>(in); n; --n) {
        sf::Sector s{};
        if (!sf::read_sector(in,&s)) throw std::runtime_error("bad sector");
        for (unsigned i=0; i<s.mesh_count; ++i) {
            sf::SectorMesh mesh{};
            sf::MeshBody body;
            if (!sf::read_sector_mesh(in,&mesh) || !sf::read_mesh_body(in,&body))
                throw std::runtime_error("bad mesh");
            const auto& m=materials.at(mesh.material);
            unsigned faces=0;
            auto& idx=body.indices[0];
            for(unsigned k=2;k<idx.size();++k)
                faces+=idx[k-2]!=idx[k-1] && idx[k-1]!=idx[k] && idx[k]!=idx[k-2];
            printf("%u,%u,%u,%.9g,%.9g,%.9g,%.9g,%u,%u,%u,%u,%d,%u,%.3f,%.3f,%.3f,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g\n",
                    s.checksum,mesh.material,m.passes[0].texture,mesh.centre[0],mesh.centre[1],
                    mesh.centre[2],mesh.radius,m.pass_count,unsigned(m.sort_flag),
                    m.passes[0].blend_mode&0xffffff,m.alpha_ref,m.depth_bias,faces,
                    mesh.max[0]-mesh.min[0],mesh.max[1]-mesh.min[1],mesh.max[2]-mesh.min[2],
                    mesh.min[0],mesh.min[1],mesh.min[2],mesh.max[0],mesh.max[1],mesh.max[2]);
        }
    }
    return in.ok()?0:2;
}
