#pragma once
#ifdef IPAD_RASTER_TEST
#include "raster_test.h"
#endif
#ifdef IPAD_WORLD_ATLAS
#include "render_mobile/world_atlas.h"
#endif
#include "render_mobile/gles/state_batch.h"
#include "state_cache.h"
#include "layer_probe.h"
#include <OpenGLES/ES2/gl.h>
#include "shader_probe.h"

// Include after the diagnostic call wrappers, so skipped calls never enter
// the driver trace. Client pointers are scoped to individual draw runs.
namespace render::glstate {
#if defined(IPAD_SWAP_PROBE) && IPAD_SWAP_PROBE == 2
inline unsigned reducedViewports{};
#endif
inline void viewport(GLint x, GLint y, GLsizei w, GLsizei h)
{
#if defined(IPAD_SWAP_PROBE) && IPAD_SWAP_PROBE == 2
    // Keep the drawable, clears, presentation and CPU visibility identical.
    // Reduce rasterization only. This is intentionally a diagnostic image.
    if (w == 2048 && h == 1536) {
        ++reducedViewports;
        w /= 2;
        h /= 2;
    }
#endif
    if (cache.viewport.needs({x,y,w,h}, Kind::viewport)) glViewport(x,y,w,h);
}
inline void useProgram(GLuint id)
{
    if (cache.program.needs(id)) { IPAD_LAYER_CALL(programs); glUseProgram(id); }
}
inline void bindFramebuffer(GLenum target, GLuint id)
{
    if (target != GL_FRAMEBUFFER || cache.framebuffer.needs(id)) glBindFramebuffer(target, id);
}
inline void bindBuffer(GLenum target, GLuint id)
{
    auto& slot = target == GL_ARRAY_BUFFER ? cache.vertexBuffer : cache.indexBuffer;
    if (slot.needs(id)) glBindBuffer(target, id);
}
inline void activeTexture(GLenum unit)
{
    if (cache.unit.needs(unit)) {
#ifdef IPAD_STATE_BATCH_COMPARE
        ++state_batch::counts.units;
#endif
        IPAD_LAYER_CALL(units);
#ifdef IPAD_RASTER_TEST
        ++raster_test::counts.units;
#endif
        glActiveTexture(unit);
    }
}
inline void bindTexture(GLenum target, GLuint id)
{
    const unsigned i = cache.unit.value - GL_TEXTURE0;
    if (target != GL_TEXTURE_2D || !cache.unit.known || i >= cache.textures.size() || cache.textures[i].needs(id)) {
#ifdef IPAD_STATE_BATCH_COMPARE
        ++state_batch::counts.textures;
#endif
#ifdef IPAD_WORLD_ATLAS
        ++mobile::world_atlas::counts.binds;
#endif
#ifdef IPAD_RASTER_TEST
        ++raster_test::counts.binds;
        raster_test::counts.worldBinds+=raster_test::worldBinding;
#endif
        IPAD_LAYER_CALL(textures);
        glBindTexture(target, id);
    }
}
inline void capability(GLenum cap, bool on)
{
    switch (cap) {
    case GL_BLEND: if (!cache.blend.needs(on)) return; break;
    case GL_DEPTH_TEST: if (!cache.depth.needs(on)) return; break;
    case GL_CULL_FACE: if (!cache.cull.needs(on)) return; break;
    }
    if (on) glEnable(cap);
    else glDisable(cap);
}
inline void attribute(GLuint i, bool on)
{
    if (i < cache.attribs.size() && !cache.attribs[i].needs(on)) return;
    IPAD_LAYER_CALL(attributes);
    if (on) glEnableVertexAttribArray(i);
    else glDisableVertexAttribArray(i);
}
inline void depthFunc(GLenum value)
{
    if (cache.depthFunc.needs(value)) glDepthFunc(value);
}
inline void depthMask(GLboolean value)
{
    if (cache.depthMask.needs(value)) glDepthMask(value);
}
inline void frontFace(GLenum value)
{
    if (cache.winding.needs(value)) glFrontFace(value);
}
inline void cullFace(GLenum value)
{
    if (cache.face.needs(value)) glCullFace(value);
}
inline void blendEquation(GLenum value)
{
    if (cache.equation.needs(value)) glBlendEquation(value);
}
inline void blendFunc(GLenum src, GLenum dst)
{
    if (cache.factors.needs({src,dst,src,dst})) glBlendFunc(src,dst);
}
inline void blendFuncSeparate(GLenum src, GLenum dst, GLenum a, GLenum b)
{
    if (cache.factors.needs({src,dst,a,b})) glBlendFuncSeparate(src,dst,a,b);
}
// Deleted names can be immediately reused and bindings can change implicitly.
inline void deleteTextures(GLsizei n, const GLuint* ids) { reset(); glDeleteTextures(n, ids); }
inline void deleteFramebuffers(GLsizei n, const GLuint* ids) { reset(); glDeleteFramebuffers(n, ids); }
inline void deleteBuffers(GLsizei n, const GLuint* ids) { reset(); glDeleteBuffers(n, ids); }
inline void deleteProgram(GLuint id) { reset(); glDeleteProgram(id); }
} // namespace render::glstate
