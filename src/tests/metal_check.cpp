#include "engine/gfx/gpu.h"
#include "engine/gfx/gpu_context.h"
#include "engine/gfx/pixel_program.h"
#include "gpu_metal/gpu_metal.h"
#include "gpu_metal/metal_formats.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <unistd.h>
#include "engine/file/disk.h"
#include "os_macos/macos_disk.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace {
using namespace render;
using namespace gpu_value;
void require(bool ok, const char* label)
{
    if (!ok) {
        std::fprintf(stderr, "Metal check failed: %s\n", label);
        std::exit(1);
    }
}

void check_formats()
{
    for (uint32_t fmt : {kFormatR5G6B5, kFormatX1R5G5B5, kFormatA1R5G5B5}) {
        for (uint32_t bits = 0; bits < 65536; bits++) {
            const uint16_t src = bits;
            uint16_t result = 0;
            uint8_t rgba[4]{};
            metal::upload_row(fmt, reinterpret_cast<const uint8_t*>(&src), rgba, 1);
            metal::download_row(fmt, rgba, reinterpret_cast<uint8_t*>(&result), 1);
            require(result == (fmt == kFormatX1R5G5B5 ? (src | 0x8000) : src), "16-bit colour round trip");
        }
    }
    const std::array<uint16_t, 3> rgb565{0xf800, 0x07e0, 0x001f};
    std::array<uint8_t, 12> bgra{};
    metal::upload_row(kFormatR5G6B5, reinterpret_cast<const uint8_t*>(rgb565.data()), bgra.data(), rgb565.size());
    require(bgra == std::array<uint8_t, 12>{0, 0, 255, 255, 0, 255, 0, 255, 255, 0, 0, 255},
            "packed red, green and blue in Metal memory");
    const std::array<uint16_t, 2> alpha1555{0x7fff, 0xffff};
    metal::upload_row(kFormatA1R5G5B5, reinterpret_cast<const uint8_t*>(alpha1555.data()), bgra.data(),
                      alpha1555.size());
    require(bgra[3] == 0 && bgra[7] == 255, "packed alpha bit");
    const std::array<uint8_t, 4> levels{0, 85, 170, 255};
    std::array<uint8_t, 16> rgba{};
    metal::upload_row(kFormatP8, levels.data(), rgba.data(), 4);
    for (size_t i = 0; i < levels.size(); ++i) {
        require(rgba[i * 4] == levels[i] && rgba[i * 4 + 1] == levels[i] && rgba[i * 4 + 2] == levels[i] &&
                    rgba[i * 4 + 3] == 255,
                "palette channels");
    }
    const auto bc = metal::format_layout(kFormatDxt1);
    require(metal::blocks(5, bc) * bc.source_bytes == 16 && metal::blocks(2, bc) == 1, "partial BC mip level");
    auto shader =
        classify_pixel_shader("ps.1.1\ntex t0\nmul r0.rgb,t0,c0\n+mul_x2 r0.a,v0.a,t0.a\nmul_x4 r0.rgb,v0,r0\n");
    require(shader.known && shader.program == PixelProgram::kTextureVertexX4, "retail shader classification");
}

struct Vertex {
    float x, y, z, rhw;
    uint32_t colour;
    float u, v;
};

void check_frame()
{
    auto& context = metal::context();
    constexpr uint32_t side = 32;
    context.configure({.width = side,
                       .height = side,
                       .windowed = true,
                       .colour_format = kFormatX8R8G8B8,
                       .depth_format = kFormatD24S8});
    require(context.create_device({.width = side, .height = side}) == 0, "create device and compile MSL");
    context.mark_ready();
    auto& gpu = metal::gpu();
    GpuTexture* texture = nullptr;
    require(gpu.create_texture({.width = 2, .height = 2, .levels = 1, .format = kFormatA8R8G8B8}, &texture) == 0,
            "texture");
    GpuLockedRect lock{};
    require(gpu.lock_texture(texture, 0, &lock, nullptr, 0) == 0 && lock.pitch == 8, "lock texture");
    const std::array<uint32_t, 4> texels{0xff0000ff, 0xffff0000, 0xff00ff00, 0xffffffff};
    std::memcpy(lock.bits, texels.data(), sizeof(texels));
    require(gpu.unlock_texture(texture, 0) == 0, "upload");
    GpuRect rect{1, 1, 2, 2};
    require(gpu.lock_texture(texture, 0, &lock, &rect, kLockReadOnly) == 0 &&
                *static_cast<const uint32_t*>(lock.bits) == texels[3],
            "texture GPU readback");
    gpu.unlock_texture(texture, 0);

    require(gpu.clear(0, nullptr, kClearTarget | kClearDepth, 0xff102030, 1, 0) == 0, "clear");
    gpu.set_vertex_format(0x144); // XYZRHW, DIFFUSE, TEX1.
    gpu.set_render_state(GpuRenderState::kCullMode, kCullNone);
    gpu.set_render_state(GpuRenderState::kLighting, 0);
    gpu.set_texture(0, texture);
    gpu.set_stage_state(0, GpuStageState::kColourOp, kOpSelectArg1);
    gpu.set_stage_state(0, GpuStageState::kColourArg1, kArgTexture);
    gpu.set_sampler_state(0, GpuSamplerState::kMinFilter, kFilterPoint);
    gpu.set_sampler_state(0, GpuSamplerState::kMagFilter, kFilterPoint);
    const std::array<Vertex, 4> quad{{{4, 4, .5f, 1, ~0u, 0, 0},
                                      {28, 4, .5f, 1, ~0u, 1, 0},
                                      {28, 28, .5f, 1, ~0u, 1, 1},
                                      {4, 28, .5f, 1, ~0u, 0, 1}}};
    const std::array<uint16_t, 6> indices{0, 1, 2, 0, 2, 3};
    require(gpu.draw_indexed_from_memory(GpuPrimitive::kTriangleList, 0, 4, 2, indices.data(), kFormatIndex16,
                                         quad.data(), sizeof(Vertex)) == 0,
            "indexed textured quad");
    GpuSurface* back = nullptr;
    require(gpu.back_buffer(&back) == 0 && gpu.lock_surface(back, &lock, nullptr, kLockReadOnly) == 0,
            "frame readback");
    auto pixel = [&](unsigned x, unsigned y) {
        uint32_t value = 0;
        std::memcpy(&value, static_cast<uint8_t*>(lock.bits) + y * lock.pitch + 4 * x, 4);
        return value;
    };
    require(pixel(0, 0) == 0xff102030 && pixel(8, 8) == texels[0] && pixel(23, 8) == texels[1] &&
                pixel(8, 23) == texels[2] && pixel(23, 23) == texels[3],
            "pixel positions, channels and texture orientation");
    gpu.unlock_surface(back);
    // A clear is clipped to the viewport, including when a larger explicit rectangle is supplied.
    gpu.set_viewport({.x = 2, .y = 2, .width = 8, .height = 8, .max_z = 1});
    GpuRect clear_rect{0, 7, 5, 20};
    require(gpu.clear(1, &clear_rect, kClearTarget | kClearStencil, 0xffccbbaa, 1, 7) == 0, "clipped clear");
    require(gpu.clear(0, nullptr, kClearDepth, 0, 0.25f, 0) == 0, "viewport depth clear");
    gpu.set_viewport({.width = side, .height = side, .max_z = 1});
    gpu.set_render_state(GpuRenderState::kZFunc, kCompareLess);
    gpu.set_stage_state(0, GpuStageState::kColourArg1, kArgDiffuse);
    gpu.set_stage_state(0, GpuStageState::kAlphaArg1, kArgDiffuse);
    // XYZ with identity transforms. Draw a triangle at z=.4: the original quad had z=.5,
    // but the 8x8 viewport was just cleared to .25 and must occlude it.
    struct WorldVertex {
        float x, y, z;
        uint32_t colour;
    };
    const std::array<WorldVertex, 3> verts{
        {{-1, 1, .4f, 0xff123456}, {1, 1, .4f, 0xff123456}, {-1, -1, .4f, 0xff123456}}};
    gpu.set_vertex_format(0x42);
    GpuVertexBuffer* vb = nullptr;
    GpuIndexBuffer* ib = nullptr;
    require(gpu.create_vertex_buffer(sizeof(verts), kUsageDynamic, 0x42, kPoolDefault, &vb) == 0 &&
                gpu.create_index_buffer(8, 0, kFormatIndex16, kPoolDefault, &ib) == 0,
            "geometry buffers");
    void* data = nullptr;
    require(gpu.lock_vertex_buffer(vb, 0, 0, &data, kLockDiscard) == 0, "write vertices");
    std::memcpy(data, verts.data(), sizeof(verts));
    gpu.unlock_vertex_buffer(vb);
    require(gpu.lock_index_buffer(ib, 0, 0, &data, 0) == 0, "write indices");
    const std::array<uint16_t, 4> order{0, 0, 1, 2};
    std::memcpy(data, order.data(), sizeof(order));
    gpu.unlock_index_buffer(ib);
    gpu.set_stream_source(0, vb, 0, sizeof(WorldVertex));
    gpu.set_indices(ib);
    require(gpu.draw_indexed(GpuPrimitive::kTriangleList, 0, 0, 3, 1, 1) == 0, "buffered draw");
    require(gpu.lock_vertex_buffer(vb, 0, 0, &data, kLockDiscard) == 0, "discard in-flight geometry");
    std::memset(data, 0, sizeof(verts));
    gpu.unlock_vertex_buffer(vb);
    require(gpu.lock_surface(back, &lock, nullptr, kLockReadOnly) == 0, "read depth-tested geometry");
    require(pixel(3, 8) == 0xffccbbaa && pixel(8, 8) == texels[0] && pixel(15, 8) == 0xff123456 &&
                pixel(1, 8) == 0xff123456 && pixel(23, 23) == texels[3],
            "clear intersection, depth and buffer lifetime");
    gpu.unlock_surface(back);
    fs::install_disk(fs::macos::disk());
    auto scratch = (std::filesystem::temp_directory_path() / "thug2-metal.XXXXXX").string();
    require(mkdtemp(scratch.data()) != nullptr, "temporary screenshot folder");
    auto filename = std::filesystem::path(scratch) / "frame.jpg";
    require(gpu.save_surface_jpeg(filename.c_str(), back) == 0, "save JPEG");
    std::ifstream input(filename, std::ios::binary);
    require(input.get() == 0xff && input.get() == 0xd8, "JPEG header");
    input.close();
    std::filesystem::remove_all(scratch);
    gpu.set_stream_source(0, nullptr, 0, 0);
    gpu.set_indices(nullptr);
    gpu.release_vertex_buffer(vb);
    gpu.release_index_buffer(ib);
    gpu.release_surface(back);
    gpu.set_texture(0, nullptr);
    gpu.release_texture(texture);
    context.shutdown();
}
} // namespace

int main(int argc, char** argv)
{
    if (argc == 2 && std::string_view(argv[1]) == "formats") {
        check_formats();
        return 0;
    }
    if (!render::metal::context().create_instance()) {
        std::fputs("No Metal device is visible to this process.\n", stderr);
        return 77;
    }
    check_frame();
}
