#pragma once
#include "../gpu_skin.h"
#include "state_commands.h"
#include <unordered_map>
#include <SDL3/SDL.h>

namespace render::mobile::gpu_skin {
struct Entry {
    GLuint buffer{};
    unsigned stride{}, influences{};
    Palette palette;
    unsigned bytes{};
};
inline std::unordered_map<uint64_t,Entry> cache;
inline unsigned used{};
inline void release()
{
    for (auto& item : cache)
        if (item.second.buffer) glstate::deleteBuffers(1, &item.second.buffer);
    cache.clear();
    used = 0;
}
#ifdef IPAD_CITY_ROUTE
inline unsigned attempts{}, draws{}, vertices{}, uploads{}, reused{};
inline void observe()
{
    if (++attempts == 8193) {
        SDL_Log("gskin attempts=8192 draws=%u vertices=%u uploads=%u bytes=%u reused=%u GL=%x",
                draws, vertices, uploads, used, reused, glGetError());
        attempts = 1;
        draws = vertices = uploads = reused = 0;
    }
}
#endif
inline Entry* prepare(const MeshView& v, unsigned n, uint64_t version)
{
    // Immutable deep copies can share a VBO.
    if (used > 8*1024*1024 || cache.size() > 4096) release();
    auto& e = cache[version];
    if (e.buffer && e.stride == v.stride && e.influences == n && e.bytes == v.count * sizeof(Input)) return &e;
    if (e.buffer) glstate::deleteBuffers(1, &e.buffer);
    used -= e.bytes;
    e = {};
    std::vector<Input> packed;
    if (!e.palette.pack(v.bytes, v.stride, n, packed)) return nullptr;
    glGenBuffers(1, &e.buffer);
    if (!e.buffer) return nullptr;
    glstate::bindBuffer(GL_ARRAY_BUFFER, e.buffer);
    glBufferData(GL_ARRAY_BUFFER, packed.size()*sizeof(Input), packed.data(), GL_STATIC_DRAW);
    if (glGetError() != GL_NO_ERROR) {
        glstate::deleteBuffers(1, &e.buffer);
        e.buffer = 0;
        return nullptr;
    }
    e.bytes = packed.size()*sizeof(Input);
    used += e.bytes;
    e.stride = v.stride;
    e.influences = n;
#ifdef IPAD_CITY_ROUTE
    ++uploads;
#endif
    return &e;
}
}
