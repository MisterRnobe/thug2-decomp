#include "platform/route_atlas.h"
#include "platform/bvh_probe.h"
#include "render_mobile/candidates.h"
#include <cassert>
#include <sstream>
#include <iostream>
using namespace island;
struct Camera {float position[3], backward[3]{};};
struct Mesh {
    cube::Identity value;
    unsigned checksum()const{return value.material;}
    const Mesh* material()const{return this;}
    std::array<float,3> centre()const{return {value.x,value.y,value.z};}
    float radius()const{return value.r;}
};
int main(int argc,char** argv){
    assert(argc==4);
    assert(atlas::load((std::string(argv[1])+"/").c_str(),argv[2]));
    std::vector<Mesh> meshes;
    for(auto id:atlas::ids)meshes.push_back({id});
    std::vector<Mesh*> order;
    for(auto& m:meshes)order.push_back(&m);
    std::reverse(order.begin(),order.end());
    auto masks=atlas::masks;
    assert(atlas::bindScene(order));
    render::mobile::Candidates c;
    c.movers.assign(atlas::width,0);
    c.words.resize(c.movers.size());
    for(unsigned i=0;i<order.size();i+=17)c.movers[i/32]|=1u<<(i%32);
    std::ifstream in(argv[3]);
    std::string line;
    unsigned tested=0;
    while(getline(in,line)){
        if(!line.starts_with("tour eye "))continue;
        std::istringstream s(line.substr(9));
        unsigned leg,n;Camera cam;
        s>>leg>>n>>cam.position[0]>>cam.position[1]>>cam.position[2]>>cam.backward[0]>>cam.backward[2];
        if(n!=order.size())continue;
        auto* p=atlas::find(cam);
        assert(p);
        auto src=masks.data()+(p-atlas::masks.data());
        atlas::select(cam,c);
        for(unsigned i=0;i<n;++i){
            unsigned j=n-1-i;
            bool expected=i%17==0 || !(src[j/32]&(1u<<(j%32)));
            assert(c.contains(i)==expected);
        }
        if(n%32)assert(!(c.words.back()>>(n%32)));
        ++tested;
    }
    assert(tested);
    std::cout<<argv[2]<<" "<<tested<<" views "<<atlas::keys.size()<<" masks "<<atlas::directional/2<<" directional\n";
}
