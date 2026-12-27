#include "targets.h"
#include "effects.h"
#include "gles_state.h"
#include <OpenGLES/ES2/glext.h>
#include "particles.h"
#include "render_mobile/mobile_particles.h"
#include "render_mobile/world.h"
#include <SDL3/SDL.h>
#include <algorithm>

#include "wait_trace.h"
#include "state_commands.h"

namespace render::gles {
// Finish client arrays and the transparent layer while the old target is still alive.
void finish_target()
{
    particles::finish();
    invalidate_draw_state();
}

// All views have finished and the next scene starts with a full depth clear.
// Resolve transparent layers first, since they may still sample this depth.
void discard_scene_depth(GpuTexture* scene)
{
    auto* target = state().target;
    if (!optimizeSubmission || !scene || !target || target == state().back ||
        target->image != scene->image || !target->image->attachment)
        return;
    finish_target();
    glstate::bindFramebuffer(GL_FRAMEBUFFER, target->image->framebuffer);
    constexpr GLenum depth = GL_DEPTH_ATTACHMENT;
    glDiscardFramebufferEXT(GL_FRAMEBUFFER, 1, &depth);
}

namespace {
void attach(Image& colour, const std::shared_ptr<Image>& depth, unsigned w, unsigned h, bool sample)
{
    if (!depth) {
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, 0);
        colour.attachment.reset();
        colour.depthSampled = false;
        return;
    }
    // A depth surface may be shared by both history buffers. Switching colour
    // targets must not redefine either texture while its contents are needed.
    if (depth->depthWidth != w || depth->depthHeight != h || depth->depthSampled != sample) {
        depth->depthWidth = w;
        depth->depthHeight = h;
        depth->depthSampled = sample && particles::attach_depth(*depth, w, h);
        if (!depth->depthSampled) {
            if (!depth->depth)
                glGenRenderbuffers(1, &depth->depth);
            glBindRenderbuffer(GL_RENDERBUFFER, depth->depth);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w, h);
        }
        ++mobile::stats.allocations;
    }
    if (depth->depthSampled)
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth->depthTexture, 0);
    else
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth->depth);
    colour.attachment = depth;
    colour.depthSampled = depth->depthSampled;
}
} // namespace

// SDL owns the drawable FBO and the original depth renderbuffer.
// Restore it before UIKit resizes it or when leaving the reduced path.
void restore_drawable_depth()
{
    auto& s = state();
    if (!s.drawableDepth) return;
    glstate::bindFramebuffer(GL_FRAMEBUFFER, s.drawable);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, s.drawableDepth);
    s.drawableDepth = 0;
    s.back->image->attachment.reset();
    s.back->image->depthSampled = false;
}

static void direct_depth(State& s)
{
    if (!directRequested || mobile_particles::divisor() == 1) {
        restore_drawable_depth();
        return;
    }
    if (s.drawableDepth || !s.default_depth || !particles::depth_supported()) return;
    GLint original = 0, type = 0;
    glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                          GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
    if (type != GL_RENDERBUFFER) return;
    glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                          GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &original);
    if (!original) return;
    s.drawableDepth = original;
    auto& back = *s.back->image;
    auto& depth = *s.default_depth->image;
    const auto w = scaled(back.desc.width, back.scaleEighths);
    const auto h = scaled(back.desc.height, back.scaleEighths);
    glstate::activeTexture(GL_TEXTURE0);
    if (depth.depthTexture && depth.depthWidth == w && depth.depthHeight == h) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth.depthTexture, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            return restore_drawable_depth();
    } else {
        if (!particles::attach_depth(depth, w, h))
            return restore_drawable_depth();
        depth.depthWidth = w;
        depth.depthHeight = h;
    }
    back.attachment = s.default_depth->image;
    back.depthSampled = true;
    SDL_Log("direct sampled depth %ux%u", w, h);
}

void use_target()
{
    auto& s = state();
    if (!s.target || s.target == s.back) {
        glstate::bindFramebuffer(GL_FRAMEBUFFER, s.drawable);
        if (s.back) direct_depth(s);
        return;
    }
    auto& img = *s.target->image;
    const bool scene = img.desc.width == s.settings.width && img.desc.height == s.settings.height &&
                       (img.desc.usage & gpu_value::kUsageRenderTarget) && img.desc.format == gpu_value::kFormatX8R8G8B8;
    const auto* surface = s.depth;
    const auto depth = surface && surface->image.get() != &img ? surface->image : nullptr;
    const bool sample = depth && scene && mobile_particles::divisor() > 1 && particles::depth_supported();
    unsigned scale = scene ? sceneScale : 8;
    bool fresh = !img.framebuffer;
    if (fresh)
        glGenFramebuffers(1, &img.framebuffer);
    glstate::bindFramebuffer(GL_FRAMEBUFFER, img.framebuffer);
    for (;;) {
        const auto w = std::max(1u, scaled(img.desc.width, scale));
        const auto h = std::max(1u, scaled(img.desc.height, scale));
        const bool resize = fresh || img.scaleEighths != scale;
        if (!resize && img.attachment == depth && img.depthSampled == sample &&
            (!depth || (depth->depthWidth == w && depth->depthHeight == h && depth->depthSampled == sample)))
            return;
        if (resize) {
            glstate::activeTexture(GL_TEXTURE0);
            if (!img.texture)
                glGenTextures(1, &img.texture);
            glstate::bindTexture(GL_TEXTURE_2D, img.texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            img.set_wrap(GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, img.texture, 0);
            img.dirty = false;
            img.scaleEighths = scale;
            ++mobile::stats.allocations;
        }
        attach(img, depth, w, h, sample);
        const auto status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (status == GL_FRAMEBUFFER_COMPLETE)
            return;
        SDL_Log("mobile framebuffer %ux%u incomplete GL=%x", w, h, status);
        if (scale == 8)
            return;
        sceneScale = scale = 8;
    }
}
} // namespace render::gles
