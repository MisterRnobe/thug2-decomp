#pragma once
#include "render_mobile/geometry.h"
#include "layer_probe.h"

namespace render::mobile {
// Only valid inside a consecutive run of client-array draws with ARRAY_BUFFER
// zero. The driver consumes fresh client bytes at every glDrawElements.
struct ClientLayout {
    uintptr_t base{};
    unsigned stride{}, colour{}, uv{};
    bool update(uintptr_t address, const MeshView& mesh)
    {
        const bool same = stride && base == address && stride == mesh.stride &&
                          colour == mesh.colour && uv == mesh.uv;
        *this = {address, mesh.stride, mesh.colour, mesh.uv};
#if defined(IPAD_STREAM_COMPARE) || defined(IPAD_NOOP_COMPARE)
        return true;
#elif defined(IPAD_LAYER_COMPARE)
        return !layer_probe::enabled || !same;
#else
        return !same;
#endif
    }
};
}
