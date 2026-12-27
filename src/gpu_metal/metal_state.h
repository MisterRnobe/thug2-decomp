#pragma once
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include "engine/gfx/gpu.h"
#include "engine/gfx/gpu_context.h"
#include "engine/gfx/pixel_program.h"
#include <SDL3/SDL_metal.h>
#include <array>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace render::metal {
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
    GpuTextureDesc desc{};
    id<MTLTexture> texture;
    std::vector<Level> levels;
};
struct Buffer : Object {
    id<MTLBuffer> data;
    bool used{}, locked{};
};
} // namespace render::metal
namespace render {
struct GpuTexture : metal::Object {
    std::shared_ptr<metal::Image> image;
};
struct GpuSurface : metal::Object {
    std::shared_ptr<metal::Image> image;
    uint32_t level{};
};
struct GpuIndexBuffer : metal::Buffer {
    uint32_t format{};
};
struct GpuVertexBuffer : metal::Buffer {};
struct GpuPixelShader : metal::Object {
    ShaderProgram program;
};
struct GpuQuery : metal::Object {
    id<MTLBuffer> value;
    id<MTLCommandBuffer> submitted;
};
} // namespace render
namespace render::metal {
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
struct State {
    std::recursive_mutex mutex;
    SDL_MetalView view{};
    CAMetalLayer* layer{};
    id<MTLDevice> device;
    id<MTLCommandQueue> queue;
    id<MTLLibrary> library;
    id<MTLCommandBuffer> command;
    id<MTLRenderCommandEncoder> encoder;
    id<MTLBuffer> visibility;
    id<MTLBuffer> upload_page;
    size_t upload_offset{}, staged_bytes{};
    id<MTLTexture> gamma;
    id<MTLTexture> white;
    GpuSettings settings{};
    GpuAdapterInfo adapter{};
    bool made{}, ready{}, first_present{true};
    GpuSurface *back{}, *default_depth{}, *target{}, *depth{};
    Bindings bound;
    std::map<std::array<uint32_t, 9>, id<MTLRenderPipelineState>> pipelines;
    std::map<std::array<uint32_t, 6>, id<MTLSamplerState>> samplers;
    std::map<unsigned, id<MTLDepthStencilState>> depths;
};
struct Upload {
    id<MTLBuffer> buffer;
    size_t offset{};
    uint8_t* bytes() const { return static_cast<uint8_t*>(buffer.contents) + offset; }
};
State& state();
Upload allocate_upload(size_t length);
id<MTLRenderCommandEncoder> ui_encoder();
void end_pass();
id<MTLCommandBuffer> commands();
bool flush(bool wait);
bool allocate_targets();
void clear_bindings();
GpuSize size_at(const Image& image, uint32_t level);
std::shared_ptr<Image> make_image(GpuTextureDesc desc, bool depth = false);
long copy_image(GpuSurface* src, const GpuRect* src_rect, GpuSurface* dst, const GpuRect* dst_rect, bool linear);
bool draw_copy(id<MTLTexture> src, uint32_t src_level, const GpuRect& src_area, id<MTLTexture> dst, uint32_t dst_level,
               const GpuRect& dst_area, bool linear, bool display = false);
} // namespace render::metal
