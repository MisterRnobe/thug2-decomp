#pragma once
#include "render_mobile/object_submission.h"
#include "engine/gfx/gpu.h"
#include "targets.h"
#include "engine/gfx/gpu_context.h"
#include "engine/gfx/pixel_program.h"
#include <OpenGLES/ES2/gl.h>
#ifdef IPAD_NOOP_COMPARE
#include "noop_calls.h"
#endif
#include <array>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace render::gles {
// Engine handles use explicit reference counts. Bindings and saved states own a reference too.
struct Object {
    uint32_t refs = 1;
};
template <class T>
T* retain(T* p)
{
    if (p)
        ++p->refs;
    return p;
}
template <class T>
uint32_t release(T* p)
{
    if (!p)
        return 0;
    const auto left = --p->refs;
    if (!left)
        delete p;
    return left;
}
template <class T>
void bind(T*& current, T* next)
{
    if (current != next) {
        retain(next);
        release(current);
        current = next;
    }
}
struct Level {
    std::vector<uint8_t> bytes;
    GpuRect area{};
    bool locked{}, read_only{}, gpu_modified{};
};
struct Image {
// The iOS host also includes this type when only the GLES target runs raster probes.
#if defined(IPAD_RASTER_TEST) || defined(IPAD_WALK_GROUP)
    GLuint rasterCopy{};
#endif
#ifdef IPAD_WORLD_ATLAS
    unsigned atlasVersion{};
#endif
    GpuTextureDesc desc{};
    GLuint texture{}, framebuffer{}, depth{}, depthTexture{};
    bool depthSampled{}, opaque{};
#ifdef IPAD_MIP_COMPARE
    bool mipReady{}, mipActive{};
#endif
    // Wrap modes belong to the texture object, even across texture units.
    GLenum wrapS{}, wrapT{};
    void set_wrap(GLenum s, GLenum t)
    {
#ifdef IPAD_NOOP_COMPARE
        if (noop::active) return;
#endif
        if (wrapS != s) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, s);
            wrapS = s;
        }
        if (wrapT != t) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, t);
            wrapT = t;
        }
    }
    unsigned depthWidth{}, depthHeight{};
    std::shared_ptr<Image> attachment;
    unsigned scaleEighths{8};
    bool dirty{};
    ~Image();
    std::vector<Level> levels;
};
struct Buffer : Object {
    uint64_t revision{};
    std::vector<uint8_t> data;
    GLuint name{};
    bool dynamic{}, dirty{true}, locked{};
    ~Buffer();
};
} // namespace render::gles
namespace render {
struct GpuTexture : gles::Object {
    std::shared_ptr<gles::Image> image;
};
struct GpuSurface : gles::Object {
    std::shared_ptr<gles::Image> image;
    uint32_t level{};
};
struct GpuIndexBuffer : gles::Buffer {
    mobile::CheckedStrip checked;
    uint32_t format{};
};
struct GpuVertexBuffer : gles::Buffer {};
struct GpuPixelShader : gles::Object {
    ShaderProgram program;
};
struct GpuQuery : gles::Object {};
} // namespace render
namespace render::gles {
struct Source {
    GpuVertexBuffer* buffer{};
    uint32_t offset{}, stride{};
};
constexpr size_t kStreams = 16;
struct Bindings {
    std::array<Source, kStreams> sources{};
    GpuIndexBuffer* indices{};
    std::array<GpuTexture*, kGpuSamplerCount> textures{};
    GpuPixelShader* pixel{};
};
inline constexpr unsigned programCount=10;
struct State {
    std::recursive_mutex mutex;
    GLuint controlTextures[2]{};
    unsigned controlVersions[2]{};
    GLuint drawable{}, drawableDepth{}, programs[programCount]{};
    GpuSettings settings{};
    GpuAdapterInfo adapter{};
    bool made{}, ready{}, first_present{true};
    GpuSurface *back{}, *default_depth{}, *target{}, *depth{};
    Bindings bound;
};
State& state();
Gpu& gpu();
void invalidate_draw_state();
void upload(Image&, bool world = false);
GpuSize size_at(const Image& image, uint32_t level);
std::shared_ptr<Image> make_image(GpuTextureDesc desc, bool depth = false);
} // namespace render::gles
