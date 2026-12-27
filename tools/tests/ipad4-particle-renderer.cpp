#include "render_mobile/particle_renderer.h"
#include <cassert>
#include <cmath>

int main()
{
    using namespace render::mobile_particles;
    struct Vertex { float x,y,z; uint32_t colour; float u,v; };
    struct Curve { struct { float x,y,z,w; } a,b,c; };
    Vertex v[4]{};
    const Curve path{{0,0,-500,25},{1,0,0,0},{0,1,0,0}};
    const Curve spread{{0,1,0,0},{},{}};
    BillboardBatch batch{{},{0,0,1},{1,0,0},{0,1,0},blendName,false};
    const std::array<float,4> random{1,1.5f,1,1};
    assert(batch.write(v,path,spread,2,random,0x80abcdef));
    assert(v[0].x==-23 && v[0].y==30.5f && v[2].x==27 && v[2].y==-19.5f);
    assert(v[2].colour==0x80abcdef && v[2].u==1 && v[2].v==1);
    assert(barrelFire(0xed69248cu,0x40dee0f2u));
    assert(barrelFire(0xef2f9ad5u,0x40dee0f2u));
    assert(!barrelFire(1,0x40dee0f2u));
    assert(!barrelFire(0xed69248cu,1));
    assert(clusterFor(smokeNodes[0],0x3ec64b45u)==Cluster::smoke);
    assert(clusterFor(steamNodes[1],0x934d4e5eu)==Cluster::steam);
    assert(clusterFor(pitNodes[1],0x40dee0f2u)==Cluster::pit);
    assert(clusterFor(torchNodes[1],0x40dee0f2u)==Cluster::torch);
    assert(clusterFor(smokeNodes[0],0x934d4e5eu)==Cluster::none);
    constexpr uint32_t spray=0x934d4e5eu;
    assert(mistFor(0xf0a3d4fcu,spray,35)==Mist::vent);
    assert(mistFor(0xf0a3d4fcu,spray,5)==Mist::none);
    assert(mistFor(0xe99ffaf8u,spray,0)==Mist::jet);
    assert(mistFor(0xe99ffaf8u,1,0)==Mist::none);
    assert(mistFor(0x22058722u,spray,0)==Mist::splash);
    assert(mistFor(0x893ab41au,0xb32a6258u,0)==Mist::drops);
    assert(mistFor(0x893ab41au,spray,0)==Mist::none);
    assert(layerCount(Cluster::vent)==3 && layerCount(Cluster::splash)==4);
    const uint8_t shades[][4]{{88,88,82,27},{144,144,144,24},{45,45,37,0}};
    for (auto kind : {Cluster::smoke,Cluster::steam,Cluster::pit,Cluster::torch,Cluster::vent,Cluster::splash}) {
        std::vector<Vertex> quads(4*layerCount(kind));
        Curve box=spread;
        box.a.z=300;
        Curve centred=path;
        centred.a.z-=1.5f*box.a.z;
        unsigned n=batch.cluster(quads.data(),kind,centred,box,0,1,1,2000,1,shades);
        assert(n==layerCount(kind));
        for (auto v:quads) {
            assert(unsigned(v.v*effectRows)==(kind==Cluster::smoke?9:kind==Cluster::torch || kind==Cluster::pit?8:10));
            assert(v.colour>>24);
        }
        if (kind==Cluster::pit) assert(quads.back().z-quads.front().z>250);
        assert(!batch.cluster(quads.data(),kind,centred,box,1,1,1,2000,1,shades));
    }
#ifdef IPAD_MIST_COMPARE
    Vertex steam[12]{};
    auto plume = [&](VentTest mode) {
        ventTest=mode;
        return batch.cluster(steam,Cluster::vent,path,spread,0,1,1,2000,1,shades);
    };
    assert(plume(VentTest::single)==1);
    assert(unsigned(steam[0].v*effectRows)==10 && steam[0].colour>>24);
    assert(plume(VentTest::half)==3 && divisor()==2);
    assert(plume(VentTest::quarter)==3 && divisor()==4);
    assert(plume(VentTest::cap)==3);
    Curve wide=path;
    wide.a.w=500;
    assert(batch.cluster(steam,Cluster::vent,wide,spread,0,1,1,2000,1,shades)==3);
    assert(std::abs(steam[1].x-steam[0].x-160)<.01f);
    ventTest=VentTest::normal;
#endif
    Vertex cells[12*4]{};
    for (unsigned count : {6u,8u,12u}) {
        const PlumeRule rule{123,{1,11,16},count};
        for (auto population : {0u,2u,3000u}) {
            unsigned n=batch.plume(cells,rule,path,spread,0,1,1,2000,shades,.5f,population);
            assert(n==std::min(count,population));
            for (unsigned i=0;i<4*n;++i) {
                assert(unsigned(cells[i].v*effectRows)==11);
                assert(std::isfinite(cells[i].x) && cells[i].colour>>24);
            }
        }
        assert(!batch.plume(cells,rule,path,spread,1,1,1,0,shades,0,20));
    }
    Vertex layers[12]{};
    assert(batch.fire(layers,path,spread,0,1.5f,1.5f,100,1)==3);
    for (auto vertex:layers) assert(unsigned(vertex.v*effectRows)==8);
    assert(layers[0].u!=layers[4].u && layers[4].u!=layers[8].u);
    assert(layers[0].y<layers[8].y && layers[0].colour>layers[8].colour);
    assert(!batch.fire(layers,path,spread,1,1,1.5f,100,1));
    for (unsigned row=0; row<effectRows; ++row) {
        const EffectClip clip{123,row,16};
        for (unsigned i=0; i<16; ++i) {
            assert(batch.write(v,path,spread,2,random,0x80abcdef));
            clip.map(v,i/16.f,3u<<28);
            for (auto vertex : v) {
                assert(unsigned(vertex.u*16)==((i+3)%16));
                assert(unsigned(vertex.v*effectRows)==row);
                assert(vertex.colour==0x80abcdef);
            }
        }
    }
    assert(!batch.write(v,path,spread,2,random,0x01ffffff));
    Curve mist=path;
    mist.a.w=2000;
    assert(batch.write(v,mist,spread,0,random,0x02ffffff));
    assert(std::abs(v[0].x+80)<0.001f);
    batch.blend=0xa86285a1; // FixAdd
    assert(batch.write(v,path,spread,2,random,0x00ffffff));
    batch.backward={0,0,-1};
    assert(!batch.write(v,path,spread,2,random,0xffffffff));
    auto outside=[&] { return outsideStream({},reinterpret_cast<const uint8_t*>(v),sizeof(Vertex),4); };
    assert(!outside());
    for (auto& vertex:v) vertex.z=5000;
    assert(outside());
    v[3].z=-5000;
    assert(!outside());
    v[3].z=5000;
    render::mobile_range::metres=0;
    assert(!outside());
}
