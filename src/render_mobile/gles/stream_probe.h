#pragma once
#ifdef IPAD_STREAM_COMPARE
#include "layers.h"
#include "state_commands.h"
#include <algorithm>
#include <SDL3/SDL.h>

// Only used by the streaming diagnostic. Attribute offsets in a bound VBO
// are numeric, so never perform pointer arithmetic on the null base.
namespace render::mobile::stream_probe {
inline bool enabled{}, skinned{};
struct Counts {
    unsigned frames{}, objects{}, compatible{}, uploads{}, bytes{}, errors{};
    Uint64 uploadNs{};
};
inline Counts counts{};
struct Buffer { GLuint id{}; size_t capacity{}; };
inline std::array<std::array<Buffer, 128>, 3> rings{};
inline unsigned ring{}, cursor{};
inline bool hasLast{};
inline View lastView{};
inline Layers lastLayers{};
inline unsigned lastCount{}, lastStride{}, lastColour{}, lastUv{};

inline void observe(const View& view, const MeshView& mesh, std::span<const Layer> layers)
{
    // Upper bound: ignore intervening non-object passes, but do not reorder
    // any objects or assume that two different transforms can share a draw.
    ++counts.objects;
    if (hasLast && lastCount == layers.size() && lastStride == mesh.stride &&
        lastColour == mesh.colour && lastUv == mesh.uv &&
        lastView.world == view.world && lastView.view == view.view && lastView.projection == view.projection &&
        lastView.x == view.x && lastView.y == view.y && lastView.width == view.width &&
        lastView.height == view.height && lastView.inverted == view.inverted &&
        std::equal(layers.begin(), layers.end(), lastLayers.begin()))
        ++counts.compatible;
    hasLast = true;
    lastView = view;
    lastCount = layers.size();
    lastStride = mesh.stride;
    lastColour = mesh.colour;
    lastUv = mesh.uv;
    std::copy(layers.begin(), layers.end(), lastLayers.begin());
}
inline uintptr_t bind(const MeshView& mesh)
{
    if (!enabled || !skinned || cursor >= rings[ring].size()) {
        glstate::bindBuffer(GL_ARRAY_BUFFER, 0);
        return reinterpret_cast<uintptr_t>(mesh.bytes.data());
    }
    const auto now = SDL_GetTicksNS();
    auto& buffer = rings[ring][cursor++];
    if (!buffer.id) glGenBuffers(1, &buffer.id);
    glstate::bindBuffer(GL_ARRAY_BUFFER, buffer.id);
    const auto size = mesh.bytes.size();
    if (size > buffer.capacity) {
        buffer.capacity = (size + 1023) & ~size_t(1023);
        glBufferData(GL_ARRAY_BUFFER, buffer.capacity, nullptr, GL_STREAM_DRAW);
    }
    glBufferSubData(GL_ARRAY_BUFFER, 0, size, mesh.bytes.data());
    ++counts.uploads;
    counts.bytes += size;
    counts.uploadNs += SDL_GetTicksNS() - now;
    return 0;
}
inline void advance()
{
    ++counts.frames;
    if (glGetError() != GL_NO_ERROR) ++counts.errors;
    ring = (ring+1)%rings.size();
    cursor = 0;
    hasLast = false;
}
inline void release()
{
    for (auto& frame : rings)
        for (auto& b : frame) {
            if (b.id) glstate::deleteBuffers(1, &b.id);
            b = {};
        }
}
} // namespace render::mobile::stream_probe
#endif
