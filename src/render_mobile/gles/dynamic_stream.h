#pragma once
#ifdef IPAD_DYNAMIC_BATCH
#include "../dynamic_batch.h"
#include "state_commands.h"
#include <SDL3/SDL.h>

namespace render::mobile::dynamic_stream {
inline GLuint buffer{};
#ifdef IPAD_CITY_ROUTE
inline unsigned frames{}, meshes{}, blocks{}, draws{}, bytes{}, fallbacks{};
#endif
inline uintptr_t upload(const MeshView& v)
{
    if (!buffer) glGenBuffers(1, &buffer);
    if (buffer) {
        glstate::bindBuffer(GL_ARRAY_BUFFER, buffer);
        // Replace the store instead of modifying a buffer still in use on SGX.
        glBufferData(GL_ARRAY_BUFFER, v.bytes.size(), v.bytes.data(), GL_STREAM_DRAW);
        if (glGetError() == GL_NO_ERROR) return 0;
    }
#ifdef IPAD_CITY_ROUTE
    ++fallbacks;
#endif
    glstate::bindBuffer(GL_ARRAY_BUFFER, 0);
    return reinterpret_cast<uintptr_t>(v.bytes.data());
}
inline void advance()
{
#ifdef IPAD_CITY_ROUTE
    if (++frames == 120) {
        SDL_Log("dyn frames=%u meshes=%u blocks=%u draws=%u bytes=%u fallbacks=%u GL=%x",
                frames, meshes, blocks, draws, bytes, fallbacks, glGetError());
        frames = meshes = blocks = draws = bytes = fallbacks = 0;
    }
#endif
}
inline void release()
{
    if (buffer) glstate::deleteBuffers(1, &buffer);
    buffer = 0;
}
}
#endif
