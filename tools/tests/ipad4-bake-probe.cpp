#define IPAD_BAKE_POTENTIAL_PROBE
#include "render_mobile/gles/bake_probe.h"
#include <cassert>
#include <limits>
using namespace render::mobile;

int main()
{
    struct VertexData { float xyz[3]; uint32_t colour; float uv[4]; };
    VertexData data[] = {
        {{}, 0xff000000, {0,0,0,0}},
        {{}, 0xff000000, {1,0,2,0}},
        {{}, 0xff000000, {0,1,0,4}},
    };
    MeshView v{{reinterpret_cast<const uint8_t*>(data),sizeof(data)}, {}, 3, 32, 12, 16};
    assert(bake::classify(v,2,true,1024,1024) == bake::shared);
    data[2].uv[3] = 3;
    assert(bake::classify(v,2,true,512,512) == bake::small);
    assert(bake::classify(v,2,true,512,513) == bake::large);
    data[1].colour = 0;
    assert(bake::classify(v,2,true,128,128) == bake::alpha);
    assert(bake::classify(v,2,false,128,128) == bake::small);
    assert(bake::classify(v,3,false,128,128) == bake::layout);
    data[1].uv[0] = std::numeric_limits<float>::infinity();
    assert(bake::classify(v,2,false,128,128) == bake::layout);
    v.count = 4;
    assert(bake::classify(v,2,false,128,128) == bake::layout);
}
