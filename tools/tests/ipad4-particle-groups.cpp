#include "render_mobile/particle_groups.h"
#include <cassert>
#include <cmath>

using namespace render::mobile_particles;
struct Vertex { float x,y,z; uint32_t colour; float u,v; };
using Quad = std::array<Vertex,4>;
static_assert(sizeof(Quad)==96);

Quad quad(float x)
{
    return {{{x,0,0,0x40102030,0,0},{x+1,0,0,0x40102030,1,0},
             {x+1,1,0,0x40102030,1,1},{x,1,0,0x40102030,0,1}}};
}

int main()
{
    GroupBatch batch;
    std::array<Quad,16> input;
    auto build = [&](unsigned count, unsigned segments, GroupClip clip={},bool remap=false) {
        const auto copy=input;
        auto n=batch.build(reinterpret_cast<const uint8_t*>(input.data()),count,24,segments,clip,160,remap);
        assert(std::memcmp(copy.data(),input.data(),sizeof input)==0);
        return n;
    };
    input.fill(quad(0));
    const GroupClip clip{151,304};
    assert(build(16,1,clip)==4);
    assert(batch.data.size()==4*sizeof(Quad));
    Quad first;
    std::memcpy(&first,batch.data.data(),sizeof first);
    for (auto v:first) {
        assert(v.u>0 && v.u<1 && v.v>0 && v.v<1);
        assert(unsigned(v.u*64)==59 && unsigned(v.v*19)==18);
        assert((v.colour>>24)==128);
    }
    assert(first[0].x<0 && first[2].x>1);
    assert(!build(0,1,clip) && !build(1,1,clip) && !build(3,2));
    input[1]=quad(50);
    assert(!build(2,1,clip)); // separate objects
    assert(build(3,1,clip)==2);
    Quad isolated;
    std::memcpy(&isolated,batch.data.data()+96,96);
    assert(isolated[0].x==50 && unsigned(isolated[0].u*64)==56);
    input[1]=quad(0);
    for (auto& v:input[1]) v.u*=.5f;
    assert(!build(2,1)); // random atlas quadrants must not merge
    assert(build(2,1,clip,true)==1); // canonicalize per-sprite flipbook frames
    assert(!build(2,1,{},true));
    input.fill(quad(0));
    assert(build(4,2)==2);
    input[3]=quad(20);
    assert(!build(4,2)); // same head, diverging tails
    for (unsigned i=0;i<16;++i) input[i]=quad(float(i)*5);
    assert(!build(16,1,clip));
    input[15]=input[7];
    assert(build(16,1,clip)==15);
    std::array<GroupPoint,8> trail{};
    for (unsigned i=0;i<8;++i) trail[i]={float(i%2),float(i%4/2),0,0x50000000};
    auto* bytes=reinterpret_cast<const uint8_t*>(trail.data());
    assert(batch.build(bytes,2,16,1,{},0,false)==1);
    assert(batch.data.size()==64);
    assert(!batch.build(bytes,2,16,1,clip,0,false));
    assert(!batch.build(bytes,2,16,0,{},0,false));
    assert(!batch.build(bytes,2,12,1,{},0,false));
}
