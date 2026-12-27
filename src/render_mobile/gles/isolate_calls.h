#pragma once
#include "platform/isolate.h"
#include <OpenGLES/ES2/gl.h>
#include <OpenGLES/ES2/glext.h>
#include <functional>
#include <vector>

// The recorder lives only for one frozen frame. GL objects stay owned by
// the game. Client arrays and transient uniform values must be copied.
namespace island {
using Call=std::function<void()>;
inline std::vector<Call> tape;
inline bool recording;
#if defined(IPAD_TRIPLE) || defined(IPAD_FACADES)
inline bool dry;
#else
inline constexpr bool dry=false;
#endif
template<class F, class... A> inline void command(F fn,A... a) {
    if (dry) return;
    if (recording) tape.emplace_back([=]{ fn(a...); });
    fn(a...);
}
inline void resourceChange() { if (recording || dry) ++errors; }
void attrib(GLuint,GLint,GLenum,GLboolean,GLsizei,const void*);
void elements(GLenum,GLsizei,GLenum,const void*);
void arrays(GLenum,GLint,GLsizei);
void uniform(GLint,GLsizei,const GLfloat*,int,GLboolean=GL_FALSE);
void discard(GLenum,GLsizei,const GLenum*);
void target(GLenum,GLuint);
void texture(GLenum,GLuint);
void rect(bool,GLint,GLint,GLsizei,GLsizei);
}
#ifndef ISOLATE_IMPL
#ifdef IPAD_FACADES
#define ISLAND_GLES_AUDIT
#include "audit.h"
#include "frame_capture.h"
#define ISLAND_WATCH(name,fn,...) ::island::audit::invoke<::island::audit::name>(fn,__VA_ARGS__)
#else
#define ISLAND_WATCH(name,fn,...) fn(__VA_ARGS__)
#define ISLAND_CAPTURE(name,fn,...) fn(__VA_ARGS__)
#endif
#if defined(IPAD_TRIPLE) || defined(IPAD_FACADES)
#define glGetError() (::island::dry ? GLenum(GL_NO_ERROR) : glGetError())
#endif
#define glDrawArrays(...) ISLAND_CAPTURE(glDrawArrays,[](auto... xs){ISLAND_WATCH(DrawArrays,::island::arrays,xs...);},__VA_ARGS__)
#define glDrawElements(...) ISLAND_CAPTURE(glDrawElements,[](auto... xs){ISLAND_WATCH(DrawElements,::island::elements,xs...);},__VA_ARGS__)
#define glVertexAttribPointer(...) ISLAND_CAPTURE(glVertexAttribPointer,[](auto... xs){::island::attrib(xs...);},__VA_ARGS__)
#define glUniformMatrix4fv(...) ISLAND_CAPTURE(glUniformMatrix4fv,[](auto l,auto n,auto t,auto p){ISLAND_WATCH(vectorValue,::island::uniform,l,n,p,16,t);},__VA_ARGS__)
#define glUniform3fv(...) ISLAND_CAPTURE(glUniform3fv,[](auto l,auto n,auto p){ISLAND_WATCH(vectorValue,::island::uniform,l,n,p,3,GL_FALSE);},__VA_ARGS__)
#define glUniform4fv(...) ISLAND_CAPTURE(glUniform4fv,[](auto l,auto n,auto p){ISLAND_WATCH(vectorValue,::island::uniform,l,n,p,4,GL_FALSE);},__VA_ARGS__)
#define glDiscardFramebufferEXT(...) ISLAND_CAPTURE(glDiscardFramebufferEXT,[](auto... xs){::island::discard(xs...);},__VA_ARGS__)
#define glBindFramebuffer(...) ISLAND_CAPTURE(glBindFramebuffer,[](auto... xs){ISLAND_WATCH(BindFramebuffer,::island::target,xs...);},__VA_ARGS__)
#define glViewport(...) ISLAND_CAPTURE(glViewport,[](auto... xs){::island::rect(false,xs...);},__VA_ARGS__)
#define glScissor(...) ISLAND_CAPTURE(glScissor,[](auto... xs){::island::rect(true,xs...);},__VA_ARGS__)
#define glActiveTexture(...) ISLAND_CAPTURE(glActiveTexture,[](auto... xs){ISLAND_WATCH(ActiveTexture,[](auto... xs){::island::command(glActiveTexture,xs...);},xs...);},__VA_ARGS__)
#define glBindBuffer(...) ISLAND_CAPTURE(glBindBuffer,[](auto... xs){ISLAND_WATCH(BindBuffer,[](auto... xs){::island::command(glBindBuffer,xs...);},xs...);},__VA_ARGS__)
#define glBindRenderbuffer(...) ISLAND_CAPTURE(glBindRenderbuffer,[](auto... xs){::island::command(glBindRenderbuffer,xs...);},__VA_ARGS__)
#define glBindTexture(...) ISLAND_CAPTURE(glBindTexture,[](auto... xs){ISLAND_WATCH(BindTexture,::island::texture,xs...);},__VA_ARGS__)
#define glBlendColor(...) ISLAND_CAPTURE(glBlendColor,[](auto... xs){::island::command(glBlendColor,xs...);},__VA_ARGS__)
#define glBlendEquation(...) ISLAND_CAPTURE(glBlendEquation,[](auto... xs){::island::command(glBlendEquation,xs...);},__VA_ARGS__)
#define glBlendFunc(...) ISLAND_CAPTURE(glBlendFunc,[](auto... xs){::island::command(glBlendFunc,xs...);},__VA_ARGS__)
#define glBlendFuncSeparate(...) ISLAND_CAPTURE(glBlendFuncSeparate,[](auto... xs){::island::command(glBlendFuncSeparate,xs...);},__VA_ARGS__)
#define glClear(...) ISLAND_CAPTURE(glClear,[](auto... xs){::island::command(glClear,xs...);},__VA_ARGS__)
#define glClearColor(...) ISLAND_CAPTURE(glClearColor,[](auto... xs){::island::command(glClearColor,xs...);},__VA_ARGS__)
#define glClearDepthf(...) ISLAND_CAPTURE(glClearDepthf,[](auto... xs){::island::command(glClearDepthf,xs...);},__VA_ARGS__)
#define glClearStencil(...) ISLAND_CAPTURE(glClearStencil,[](auto... xs){::island::command(glClearStencil,xs...);},__VA_ARGS__)
#define glColorMask(...) ISLAND_CAPTURE(glColorMask,[](auto... xs){::island::command(glColorMask,xs...);},__VA_ARGS__)
#define glCopyTexSubImage2D(...) ISLAND_CAPTURE(glCopyTexSubImage2D,[](auto... xs){::island::command(glCopyTexSubImage2D,xs...);},__VA_ARGS__)
#define glCullFace(...) ISLAND_CAPTURE(glCullFace,[](auto... xs){::island::command(glCullFace,xs...);},__VA_ARGS__)
#define glDepthFunc(...) ISLAND_CAPTURE(glDepthFunc,[](auto... xs){::island::command(glDepthFunc,xs...);},__VA_ARGS__)
#define glDepthMask(...) ISLAND_CAPTURE(glDepthMask,[](auto... xs){::island::command(glDepthMask,xs...);},__VA_ARGS__)
#define glDisable(...) ISLAND_CAPTURE(glDisable,[](auto... xs){ISLAND_WATCH(Disable,[](auto... xs){::island::command(glDisable,xs...);},xs...);},__VA_ARGS__)
#define glDisableVertexAttribArray(...) ISLAND_CAPTURE(glDisableVertexAttribArray,[](auto... xs){::island::command(glDisableVertexAttribArray,xs...);},__VA_ARGS__)
#define glEnable(...) ISLAND_CAPTURE(glEnable,[](auto... xs){ISLAND_WATCH(Enable,[](auto... xs){::island::command(glEnable,xs...);},xs...);},__VA_ARGS__)
#define glEnableVertexAttribArray(...) ISLAND_CAPTURE(glEnableVertexAttribArray,[](auto... xs){::island::command(glEnableVertexAttribArray,xs...);},__VA_ARGS__)
#define glFramebufferRenderbuffer(...) ISLAND_CAPTURE(glFramebufferRenderbuffer,[](auto... xs){::island::command(glFramebufferRenderbuffer,xs...);},__VA_ARGS__)
#define glFramebufferTexture2D(...) ISLAND_CAPTURE(glFramebufferTexture2D,[](auto... xs){::island::command(glFramebufferTexture2D,xs...);},__VA_ARGS__)
#define glFrontFace(...) ISLAND_CAPTURE(glFrontFace,[](auto... xs){::island::command(glFrontFace,xs...);},__VA_ARGS__)
#define glGenerateMipmap(...) ISLAND_CAPTURE(glGenerateMipmap,[](auto... xs){::island::command(glGenerateMipmap,xs...);},__VA_ARGS__)
#define glPolygonOffset(...) ISLAND_CAPTURE(glPolygonOffset,[](auto... xs){ISLAND_WATCH(PolygonOffset,[](auto... xs){::island::command(glPolygonOffset,xs...);},xs...);},__VA_ARGS__)
#define glTexParameteri(...) ISLAND_CAPTURE(glTexParameteri,[](auto... xs){::island::command(glTexParameteri,xs...);},__VA_ARGS__)
#define glUniform1f(...) ISLAND_CAPTURE(glUniform1f,[](auto... xs){ISLAND_WATCH(Uniform1f,[](auto... xs){::island::command(glUniform1f,xs...);},xs...);},__VA_ARGS__)
#define glUniform1i(...) ISLAND_CAPTURE(glUniform1i,[](auto... xs){ISLAND_WATCH(Uniform1i,[](auto... xs){::island::command(glUniform1i,xs...);},xs...);},__VA_ARGS__)
#define glUniform2f(...) ISLAND_CAPTURE(glUniform2f,[](auto... xs){ISLAND_WATCH(Uniform2f,[](auto... xs){::island::command(glUniform2f,xs...);},xs...);},__VA_ARGS__)
#define glUniform3f(...) ISLAND_CAPTURE(glUniform3f,[](auto... xs){ISLAND_WATCH(Uniform3f,[](auto... xs){::island::command(glUniform3f,xs...);},xs...);},__VA_ARGS__)
#define glUniform4f(...) ISLAND_CAPTURE(glUniform4f,[](auto... xs){ISLAND_WATCH(Uniform4f,[](auto... xs){::island::command(glUniform4f,xs...);},xs...);},__VA_ARGS__)
#define glUseProgram(...) ISLAND_CAPTURE(glUseProgram,[](auto... xs){ISLAND_WATCH(UseProgram,[](auto... xs){::island::command(glUseProgram,xs...);},xs...);},__VA_ARGS__)
#define glVertexAttrib2f(...) ISLAND_CAPTURE(glVertexAttrib2f,[](auto... xs){::island::command(glVertexAttrib2f,xs...);},__VA_ARGS__)
#define glVertexAttrib4f(...) ISLAND_CAPTURE(glVertexAttrib4f,[](auto... xs){::island::command(glVertexAttrib4f,xs...);},__VA_ARGS__)
#define glDeleteBuffers(...) ISLAND_CAPTURE(glDeleteBuffers,[](auto... xs){(::island::resourceChange(),glDeleteBuffers(xs...));},__VA_ARGS__)
#define glDeleteFramebuffers(...) ISLAND_CAPTURE(glDeleteFramebuffers,[](auto... xs){(::island::resourceChange(),glDeleteFramebuffers(xs...));},__VA_ARGS__)
#define glDeleteTextures(...) ISLAND_CAPTURE(glDeleteTextures,[](auto... xs){(::island::resourceChange(),glDeleteTextures(xs...));},__VA_ARGS__)
#define glDeleteProgram(...) ISLAND_CAPTURE(glDeleteProgram,[](auto... xs){(::island::resourceChange(),glDeleteProgram(xs...));},__VA_ARGS__)
#define glDeleteRenderbuffers(...) ISLAND_CAPTURE(glDeleteRenderbuffers,[](auto... xs){(::island::resourceChange(),glDeleteRenderbuffers(xs...));},__VA_ARGS__)
#define glBufferData(...) ISLAND_CAPTURE(glBufferData,[](auto... xs){(::island::resourceChange(),glBufferData(xs...));},__VA_ARGS__)
#define glBufferSubData(...) ISLAND_CAPTURE(glBufferSubData,[](auto... xs){(::island::resourceChange(),glBufferSubData(xs...));},__VA_ARGS__)
#endif
