#include "render_mobile/mobile_particles.h"
#include "render_mobile/water_ribbon.h"
#include <cassert>
#include <cmath>

int main()
{
    using namespace render::mobile_particles;
    const uint32_t jet = 0xe8e5692bu, foam = 0xc705151fu;
    assert(sprayDivisor(jet)==0 && sprayDivisor(foam)==12);
    assert(sprayDivisor(0x96e14de7u)==0 && sprayDivisor(0)==1);
    struct Point { float x,y,z,w; };
    struct Curve { Point a,b,c; };
    struct Vertex { float x,y,z; uint32_t colour; float u,v; };
    Vertex vertices[4*waterSegments]{};
    const Curve path{{0,0,0,16},{0,-100,0,0},{}}, spread{{2,0,0,0},{},{}};
    waterRibbon(vertices,path,spread,{1,0,0},{0,1,0},.25f,1.f,1.f,.5f,0xffffff);
    assert(vertices[0].y==-25 && vertices[2].y < -25);
    assert(vertices[0].x+vertices[1].x==6);
    assert(vertices[4*waterSegments-1].y==-100);
    assert((vertices[4*waterSegments-1].colour>>24)==0);
    for (int i=4; i<4*waterSegments; i+=4) {
        assert(vertices[i].x==vertices[i-1].x && vertices[i].y==vertices[i-1].y);
        assert(vertices[i].v==vertices[i-1].v && vertices[i].v>=0 && vertices[i].v<=1);
    }
    assert(sprayFrame(0,0)==0 && sprayFrame(999,0)==31 && sprayFrame(1000,0)==0);
    for (unsigned frame=0; frame<32; ++frame) {
        waterRibbon(vertices,path,spread,{1,0,0},{0,1,0},.25f,1.f,1.f,.5f,0xffffff,frame);
        for (auto v:vertices) {
            assert(unsigned(v.u*16)==frame%16 && unsigned(v.v*2)==frame/16);
            assert(v.u*1024-64*(frame%16)>=1 && v.u*1024-64*(frame%16)<=63);
        }
        assert(vertices[0].v < vertices[2].v);
        assert(vertices[0].x+vertices[1].x==6);
    }
    mode=Mode::full;
    assert(sprayDivisor(jet)==1 && sprayDivisor(foam)==1);
    mode=Mode::limited;
    waterDivisor=6;
    assert(sprayDivisor(jet)==6 && sprayDivisor(foam)==3);
    assert(sprayDivisor(0xe99ffaf8u)==1 && sprayDivisor(0)==1);
    const std::array<float,3> eye{};
    assert(scale(eye,0,0,300,30,40)==1.f);
    assert(std::abs(scale(eye,0,0,300,30,40,true)-0.39f)<1e-5f);
    assert(scale(eye,0,0,0,0,0,true)==1.f);
    assert(scale(eye,0,0,1000,30,40,true)==1.f);
    for (auto m : {Mode::full, Mode::half, Mode::quarter, Mode::off}) {
        mode = m;
        assert(sprayDivisor(jet)==1 && sprayDivisor(foam)==1);
        assert(scale(eye,0,0,20,30,40,true)==1.f);
    }
    unsigned count=0;
    for (unsigned i=0;i<60000;++i) {
        assert(keepDrop(i,1));
        count+=keepDrop(i,6);
        if (keepDrop(i,12)) assert(keepDrop(i,6));
    }
    assert(count>=9900 && count<=10100);
}
