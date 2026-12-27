#pragma once
// Only the diagnostic target includes this after GLES declarations. Keep
// evaluating arguments (including matrices and client arrays) in both modes.
// Resource lifetime calls are counted separately to detect cold legs.
#include <OpenGLES/ES2/glext.h>
#include "noop.h"

namespace render::gles::noop {
template<class... Args>
__attribute__((noinline)) void consume(Args... args)
{
    // An opaque call keeps client memory and prepared values live under LTO.
    ((void)args, ...);
    asm volatile("" : : : "memory");
}
} // namespace render::gles::noop

#define IPAD_GL_SKIP(fn, ...) (::render::gles::noop::active ? ::render::gles::noop::consume(__VA_ARGS__) : fn(__VA_ARGS__))
#ifdef IPAD_GL_STAGES
#define IPAD_GL_DRAW(fn, ...) (++::render::gles::noop::draws, \
    (::render::gles::noop::active || ::render::gles::noop::mode == ::render::gles::noop::Mode::nodraw) \
        ? ::render::gles::noop::consume(__VA_ARGS__) : fn(__VA_ARGS__))
#else
#define IPAD_GL_DRAW(fn, ...) (::render::gles::noop::active ? (++::render::gles::noop::draws, ::render::gles::noop::consume(__VA_ARGS__)) : fn(__VA_ARGS__))
#endif
#define IPAD_GL_COLD(fn, ...) ((void)(::render::gles::noop::active && ++::render::gles::noop::cold), fn(__VA_ARGS__))
#define glActiveTexture(...) IPAD_GL_SKIP(glActiveTexture, __VA_ARGS__)
#define glAttachShader(...) IPAD_GL_COLD(glAttachShader, __VA_ARGS__)
#define glBindAttribLocation(...) IPAD_GL_COLD(glBindAttribLocation, __VA_ARGS__)
#define glBindBuffer(...) IPAD_GL_SKIP(glBindBuffer, __VA_ARGS__)
#define glBindFramebuffer(...) IPAD_GL_SKIP(glBindFramebuffer, __VA_ARGS__)
#define glBindRenderbuffer(...) IPAD_GL_SKIP(glBindRenderbuffer, __VA_ARGS__)
#define glBindTexture(...) IPAD_GL_SKIP(glBindTexture, __VA_ARGS__)
#define glBlendColor(...) IPAD_GL_SKIP(glBlendColor, __VA_ARGS__)
#define glBlendEquation(...) IPAD_GL_SKIP(glBlendEquation, __VA_ARGS__)
#define glBlendFunc(...) IPAD_GL_SKIP(glBlendFunc, __VA_ARGS__)
#define glBlendFuncSeparate(...) IPAD_GL_SKIP(glBlendFuncSeparate, __VA_ARGS__)
#define glBufferData(...) IPAD_GL_SKIP(glBufferData, __VA_ARGS__)
#define glBufferSubData(...) IPAD_GL_SKIP(glBufferSubData, __VA_ARGS__)
#define glCheckFramebufferStatus(...) IPAD_GL_COLD(glCheckFramebufferStatus, __VA_ARGS__)
#define glClear(...) IPAD_GL_SKIP(glClear, __VA_ARGS__)
#define glClearColor(...) IPAD_GL_SKIP(glClearColor, __VA_ARGS__)
#define glClearDepthf(...) IPAD_GL_SKIP(glClearDepthf, __VA_ARGS__)
#define glClearStencil(...) IPAD_GL_SKIP(glClearStencil, __VA_ARGS__)
#define glColorMask(...) IPAD_GL_SKIP(glColorMask, __VA_ARGS__)
#define glCompileShader(...) IPAD_GL_COLD(glCompileShader, __VA_ARGS__)
#define glCopyTexSubImage2D(...) IPAD_GL_SKIP(glCopyTexSubImage2D, __VA_ARGS__)
#define glCreateProgram(...) IPAD_GL_COLD(glCreateProgram, __VA_ARGS__)
#define glCreateShader(...) IPAD_GL_COLD(glCreateShader, __VA_ARGS__)
#define glCullFace(...) IPAD_GL_SKIP(glCullFace, __VA_ARGS__)
#define glDeleteBuffers(...) IPAD_GL_COLD(glDeleteBuffers, __VA_ARGS__)
#define glDeleteFramebuffers(...) IPAD_GL_COLD(glDeleteFramebuffers, __VA_ARGS__)
#define glDeleteProgram(...) IPAD_GL_COLD(glDeleteProgram, __VA_ARGS__)
#define glDeleteRenderbuffers(...) IPAD_GL_COLD(glDeleteRenderbuffers, __VA_ARGS__)
#define glDeleteShader(...) IPAD_GL_COLD(glDeleteShader, __VA_ARGS__)
#define glDeleteTextures(...) IPAD_GL_COLD(glDeleteTextures, __VA_ARGS__)
#define glDepthFunc(...) IPAD_GL_SKIP(glDepthFunc, __VA_ARGS__)
#define glDepthMask(...) IPAD_GL_SKIP(glDepthMask, __VA_ARGS__)
#define glDisable(...) IPAD_GL_SKIP(glDisable, __VA_ARGS__)
#define glDisableVertexAttribArray(...) IPAD_GL_SKIP(glDisableVertexAttribArray, __VA_ARGS__)
#define glDiscardFramebufferEXT(...) IPAD_GL_SKIP(glDiscardFramebufferEXT, __VA_ARGS__)
#define glDrawArrays(...) IPAD_GL_DRAW(glDrawArrays, __VA_ARGS__)
#define glDrawElements(...) IPAD_GL_DRAW(glDrawElements, __VA_ARGS__)
#define glEnable(...) IPAD_GL_SKIP(glEnable, __VA_ARGS__)
#define glEnableVertexAttribArray(...) IPAD_GL_SKIP(glEnableVertexAttribArray, __VA_ARGS__)
#define glFinish(...) IPAD_GL_COLD(glFinish, __VA_ARGS__)
#define glFramebufferRenderbuffer(...) IPAD_GL_SKIP(glFramebufferRenderbuffer, __VA_ARGS__)
#define glFramebufferTexture2D(...) IPAD_GL_SKIP(glFramebufferTexture2D, __VA_ARGS__)
#define glFrontFace(...) IPAD_GL_SKIP(glFrontFace, __VA_ARGS__)
#define glGenBuffers(...) IPAD_GL_COLD(glGenBuffers, __VA_ARGS__)
#define glGenFramebuffers(...) IPAD_GL_COLD(glGenFramebuffers, __VA_ARGS__)
#define glGenRenderbuffers(...) IPAD_GL_COLD(glGenRenderbuffers, __VA_ARGS__)
#define glGenTextures(...) IPAD_GL_COLD(glGenTextures, __VA_ARGS__)
#define glGetError() (::render::gles::noop::active ? GLenum(GL_NO_ERROR) : glGetError())
#define glGetIntegerv(...) IPAD_GL_COLD(glGetIntegerv, __VA_ARGS__)
#define glGetProgramiv(...) IPAD_GL_COLD(glGetProgramiv, __VA_ARGS__)
#define glGetRenderbufferParameteriv(...) IPAD_GL_COLD(glGetRenderbufferParameteriv, __VA_ARGS__)
#define glGetShaderInfoLog(...) IPAD_GL_COLD(glGetShaderInfoLog, __VA_ARGS__)
#define glGetShaderiv(...) IPAD_GL_COLD(glGetShaderiv, __VA_ARGS__)
#define glGetString(...) IPAD_GL_COLD(glGetString, __VA_ARGS__)
#define glGetUniformLocation(...) IPAD_GL_COLD(glGetUniformLocation, __VA_ARGS__)
#define glLinkProgram(...) IPAD_GL_COLD(glLinkProgram, __VA_ARGS__)
#define glPolygonOffset(...) IPAD_GL_SKIP(glPolygonOffset, __VA_ARGS__)
#define glReadPixels(...) IPAD_GL_COLD(glReadPixels, __VA_ARGS__)
#define glRenderbufferStorage(...) IPAD_GL_COLD(glRenderbufferStorage, __VA_ARGS__)
#define glScissor(...) IPAD_GL_SKIP(glScissor, __VA_ARGS__)
#define glShaderSource(...) IPAD_GL_COLD(glShaderSource, __VA_ARGS__)
#define glTexImage2D(...) IPAD_GL_SKIP(glTexImage2D, __VA_ARGS__)
#define glTexParameteri(...) IPAD_GL_SKIP(glTexParameteri, __VA_ARGS__)
#define glUniform1f(...) IPAD_GL_SKIP(glUniform1f, __VA_ARGS__)
#define glUniform1i(...) IPAD_GL_SKIP(glUniform1i, __VA_ARGS__)
#define glUniform2f(...) IPAD_GL_SKIP(glUniform2f, __VA_ARGS__)
#define glUniform3f(...) IPAD_GL_SKIP(glUniform3f, __VA_ARGS__)
#define glUniform3fv(...) IPAD_GL_SKIP(glUniform3fv, __VA_ARGS__)
#define glUniform4f(...) IPAD_GL_SKIP(glUniform4f, __VA_ARGS__)
#define glUniform4fv(...) IPAD_GL_SKIP(glUniform4fv, __VA_ARGS__)
#define glUniformMatrix4fv(...) IPAD_GL_SKIP(glUniformMatrix4fv, __VA_ARGS__)
#define glUseProgram(...) IPAD_GL_SKIP(glUseProgram, __VA_ARGS__)
#define glVertexAttrib2f(...) IPAD_GL_SKIP(glVertexAttrib2f, __VA_ARGS__)
#define glVertexAttrib4f(...) IPAD_GL_SKIP(glVertexAttrib4f, __VA_ARGS__)
#define glVertexAttribPointer(...) IPAD_GL_SKIP(glVertexAttribPointer, __VA_ARGS__)
#ifdef IPAD_GL_STAGES
#define glViewport(...) (::render::gles::noop::mode == ::render::gles::noop::Mode::tiny \
    ? (++::render::gles::noop::viewports, glViewport(0, 0, 1, 1)) : IPAD_GL_SKIP(glViewport, __VA_ARGS__))
#else
#define glViewport(...) IPAD_GL_SKIP(glViewport, __VA_ARGS__)
#endif
