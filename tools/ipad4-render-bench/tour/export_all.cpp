#include "formats/scene_format.h"
#include <fstream>
#include <map>
#include <cstdio>
#include <cstring>
namespace sf=scene_format;
int main(int argc,char**argv){
    if(argc!=2)return 1;
    std::ifstream file(argv[1],std::ios::binary);
    std::vector<uint8_t> data{std::istreambuf_iterator<char>(file),{}};
    if(data.empty())return 2;
    sf::MemoryStream in(data.data(),data.size());
    in.skip(sf::kHeaderSize);
    std::map<unsigned,bool> solid;
    for(auto n=sf::take<uint32_t>(in);n;--n){
        sf::Material m{};
        if(!sf::read_material(in,&m))return 3;
        solid[m.checksum]=m.pass_count && !m.sort_flag && !m.depth_bias && m.alpha_ref<=1 &&
                      (m.passes[0].blend_mode&0xffffff)==0;
    }
    for(auto n=sf::take<uint32_t>(in);n;--n){
        sf::Sector s{};
        if(!sf::read_sector(in,&s))return 4;
        for(unsigned i=0;i<s.mesh_count;i++){
            sf::SectorMesh m{};sf::MeshBody b;
            if(!sf::read_sector_mesh(in,&m)||!sf::read_mesh_body(in,&b))return 5;
            std::vector<float> t;
            if(!(s.flags&sf::kBillboard)&&b.scaled.empty()&&b.stride>=12&&
               b.vertices.size()>=size_t(b.stride)*b.vertex_count){
                auto& idx=b.indices[0];
                for(size_t k=2;k<idx.size();++k){
                    if(idx[k-2]==idx[k-1]||idx[k-1]==idx[k]||idx[k]==idx[k-2])continue;
                    for(int j:{int(k%2),1-int(k%2),2}){
                        if(idx[k-j]>=b.vertex_count)return 6;
                        float xyz[3]; memcpy(xyz,b.vertices.data()+idx[k-j]*b.stride,12);
                        t.insert(t.end(),xyz,xyz+3);
                    }
                }
            }
            unsigned count=t.size()/9;
            fwrite(&count,4,1,stdout);
            if(count)fwrite(t.data(),4,t.size(),stdout);
        }
    }
    return !in.ok();
}
