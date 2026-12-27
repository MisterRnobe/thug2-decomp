#include "render_mobile/gpu_skin.h"
#include <cassert>
#include <cmath>

using namespace render::mobile;
int main()
{
    std::array<std::array<float,16>,64> matrices{};
    for (unsigned i=0; i<matrices.size(); ++i)
        matrices[i] = {0,1,0,0, -1,0,0,0, 0,0,1,0, float(i),-2,3,1};
    std::span palette{matrices.data(), matrices.size()};
    gpu_skin::UniformCache uniforms;
    float values[480]{};
    assert(uniforms.update(values,40));
    assert(!uniforms.update(values,1));
    values[11] = 3;
    assert(uniforms.update(values,1));
    assert(uniforms.update(values,40));
    assert(!uniforms.update(values,40));
#ifdef IPAD_GPU_SKIN
    for (unsigned sets : {1, 4}) {
        std::vector<uint8_t> block(compact_skin::allocation(3, sets) + 1);
        compact_skin::stamp(block.data()+1,3,sets);
        const auto copy = block;
        const auto first = compact_skin::version(block.data()+1,3,sets);
        compact_skin::stamp(block.data()+1,3,sets);
        assert(first != compact_skin::version(block.data()+1,3,sets));
        assert(first == compact_skin::version(copy.data()+1,3,sets));
    }
#endif
    gpu_skin::Palette local;
    std::vector<gpu_skin::Input> packed;
    float rows[480];
    for (unsigned n : {1,2,3}) {
        compact_skin::Record<8> src[] = {
            {{1,2,3},12,{1,2},{63,4,0},{.5f,.25f,.25f}},
            {{4,5,6},34,{3,4},{2,255,255},{1,0,0}},
            {{7,8,9},56,{5,6},{0,1,255},{.5f,.5f,0}}
        };
        std::span<const uint8_t> bytes{reinterpret_cast<const uint8_t*>(src),sizeof(src)};
        assert(local.pack(bytes,64,n,packed) && local.rows(palette,rows));
        Vertex result[3];
        assert((skin<std::array<float,16>,Vertex,compact_skin::Record<8>>(bytes,n,palette,result)));
        for (unsigned i=0; i<3; ++i) {
            const auto& v = packed[i];
            assert(v.bgra == result[i].bgra && v.uv[1] == result[i].uv[1]);
            for (unsigned k=0; k<3; ++k) {
                float sum = 0;
                for (unsigned j=0; j<3; ++j) {
                    const float* r = rows + (v.bones[j]+k)*4;
                    sum += v.weights[j]*(r[0]*v.position[0]+r[1]*v.position[1]+r[2]*v.position[2]+r[3]);
                }
                assert(std::abs(sum-result[i].position[k]) < 1e-5f);
            }
        }
        assert(!local.rows(palette.first(20),rows));
        matrices[63][3]=1;
        assert(!local.rows(palette,rows));
        matrices[63][3]=0;
    }
    gpu_skin::Input many[41]{};
    for (unsigned i=0; i<41; ++i) many[i].bones[0]=i;
    assert(!local.pack({reinterpret_cast<const uint8_t*>(many),sizeof many},40,1,packed));
}
