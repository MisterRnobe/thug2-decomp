#include "render_mobile/position16.h"
#include <cassert>
#include <limits>
using namespace render::mobile;
int main()
{
    Vertex v{{},0x88776655,{-1.f,2.f}};
    position16::Packed p;
    for (unsigned cells=0;cells<32768;++cells) {
        for (unsigned i=0;i<3;++i)
            v.position[i]=(int((cells>>(5*i))&31)-16)*4096.f+float(i*2047)+0.03125f;
        assert(position16::encode(v,p));
        assert(p.cell==-1-int(cells) && p.bgra==v.bgra && p.uv[0]==-1 && p.uv[1]==2);
        // Match the highp float expressions in the shader independently.
        const float packed=-1.f-float(p.cell);
        for (unsigned i=0;i<3;++i) {
            const float tile=std::fmod(std::floor(packed/float(1u<<(5*i))),32.f);
            const float decoded=p.xyz[i]*0.0625f+(tile-15.5f)*4096.f;
            assert(std::abs(decoded-v.position[i])<=0.03125f);
        }
        assert(25.4*std::sqrt(position16::error2(v,p))<=1.375);
    }
    v.position[0]=-65536; v.position[1]=65535.9375f;
    assert(position16::encode(v,p) && p.xyz[0]==-32768 && p.xyz[1]==32767);
    for (float x : {65536.f,-65537.f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}) {
        v.position[0]=x;
        assert(!position16::encode(v,p));
    }
    Page page;
    Vertex tri[3]{};
    const uint16_t strip[]{0,1,2};
    MeshView mesh{{reinterpret_cast<const uint8_t*>(tri),sizeof(tri)},strip,3,sizeof(Vertex),12,16};
    Range r{};
    assert(page.append(mesh,r));
    tri[2].position[0]=65536.f;
    assert(!page.append(mesh,r) && page.vertex_count()==3 && page.indices.size()==3);
}
