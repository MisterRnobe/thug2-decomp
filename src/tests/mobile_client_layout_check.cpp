#include "render_mobile/gles/client_layout.h"
#include <cassert>

using namespace render::mobile;

int main()
{
    MeshView mesh{};
    mesh.stride = 24;
    mesh.colour = 12;
    mesh.uv = 16;
    ClientLayout layout;
    constexpr uintptr_t base = 0x1000;
#ifdef IPAD_LAYER_COMPARE
    assert(layout.update(base, mesh));
    assert(layout.update(base, mesh));
    layer_probe::enabled = true;
    layout = {};
#endif
    assert(layout.update(base, mesh));
#if defined(IPAD_NOOP_COMPARE) || defined(IPAD_STREAM_COMPARE)
    assert(layout.update(base, mesh));
#else
    assert(!layout.update(base, mesh));
    mesh.count = 200;
    assert(!layout.update(base, mesh));
    assert(layout.update(base + 4, mesh));
    mesh.stride = 48;
    assert(layout.update(base + 4, mesh));
    mesh.colour = 24;
    assert(layout.update(base + 4, mesh));
    mesh.uv = 28;
    assert(layout.update(base + 4, mesh));
    assert(!layout.update(base + 4, mesh));
    layout = {};
    assert(layout.update(base + 4, mesh));
#endif
}
