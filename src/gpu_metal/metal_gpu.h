#pragma once
#include "engine/gfx/gpu.h"

namespace render::metal {
class MetalGpu final : public Gpu {
public:
    long get_render_state(GpuRenderState state, uint32_t* value) override;
    long get_stage_state(uint32_t stage, GpuStageState state, uint32_t* value) override;
    long get_sampler_state(uint32_t sampler, GpuSamplerState state, uint32_t* value) override;
    long get_transform(GpuTransform transform, float* matrix) override;
    long get_viewport(GpuViewport* viewport) override;
    long get_vertex_format(uint32_t* fvf) override;
    long get_pixel_shader(GpuPixelShader** shader) override;
    long get_vertex_shader(GpuVertexShader** shader) override;
    long get_indices(GpuIndexBuffer** buffer) override;
    long create_texture(const GpuTextureDesc& desc, GpuTexture** texture) override;
    long lock_texture(GpuTexture* texture, uint32_t level, GpuLockedRect* locked, const GpuRect* area,
                      uint32_t flags) override;
    long unlock_texture(GpuTexture* texture, uint32_t level) override;
    long texture_surface(GpuTexture* texture, uint32_t level, GpuSurface** surface) override;
    long texture_level_size(GpuTexture* texture, uint32_t level, GpuSize* size) override;
    long texture_level_desc(GpuTexture* texture, uint32_t level, GpuLevelDesc* desc) override;
    uint32_t texture_level_count(GpuTexture* texture) override;
    uint32_t release_texture(GpuTexture* texture) override;
    long create_vertex_buffer(uint32_t bytes, uint32_t usage, uint32_t fvf, uint32_t pool,
                              GpuVertexBuffer** buffer) override;
    long lock_vertex_buffer(GpuVertexBuffer* buffer, uint32_t offset, uint32_t bytes, void** data,
                            uint32_t flags) override;
    long unlock_vertex_buffer(GpuVertexBuffer* buffer) override;
    uint32_t release_vertex_buffer(GpuVertexBuffer* buffer) override;
    uint32_t retain_vertex_buffer(GpuVertexBuffer* buffer) override;
    long create_index_buffer(uint32_t bytes, uint32_t usage, uint32_t format, uint32_t pool,
                             GpuIndexBuffer** buffer) override;
    long lock_index_buffer(GpuIndexBuffer* buffer, uint32_t offset, uint32_t bytes, void** data,
                           uint32_t flags) override;
    long unlock_index_buffer(GpuIndexBuffer* buffer) override;
    uint32_t release_index_buffer(GpuIndexBuffer* buffer) override;
    long create_render_target(const GpuSurfaceDesc& desc, GpuSurface** surface) override;
    long create_depth_surface(const GpuSurfaceDesc& desc, GpuSurface** surface) override;
    long create_offscreen_surface(uint32_t width, uint32_t height, uint32_t format, uint32_t pool,
                                  GpuSurface** surface) override;
    long set_render_target(uint32_t index, GpuSurface* surface) override;
    long set_depth_surface(GpuSurface* surface) override;
    long render_target(uint32_t index, GpuSurface** surface) override;
    long depth_surface(GpuSurface** surface) override;
    long copy_surface(GpuSurface* source, const GpuRect* source_area, GpuSurface* target, const GpuRect* target_area,
                      uint32_t filter) override;
    long read_render_target(GpuSurface* target, GpuSurface* system_copy) override;
    uint32_t release_surface(GpuSurface* surface) override;
    long surface_desc(GpuSurface* surface, GpuSurfaceDesc* desc) override;
    long lock_surface(GpuSurface* surface, GpuLockedRect* locked, const GpuRect* area, uint32_t flags) override;
    long unlock_surface(GpuSurface* surface) override;
    long back_buffer(GpuSurface** surface) override;
    long display_size(GpuSize* size) override;
    long read_front_buffer(GpuSurface* system_copy) override;
    long create_pixel_shader(const char* source, uint32_t length, GpuPixelShader** shader) override;
    uint32_t release_pixel_shader(GpuPixelShader* shader) override;
    long create_occlusion_query(GpuQuery** query) override;
    long begin_query(GpuQuery* query) override;
    long end_query(GpuQuery* query) override;
    long query_result(GpuQuery* query, void* data, uint32_t bytes, uint32_t flags) override;
    uint32_t release_query(GpuQuery* query) override;
    long set_stream_source(uint32_t stream, GpuVertexBuffer* buffer, uint32_t offset, uint32_t stride) override;
    long set_indices(GpuIndexBuffer* buffer) override;
    long get_stream_source(uint32_t stream, GpuVertexBuffer** buffer, uint32_t* offset, uint32_t* stride) override;
    long draw(GpuPrimitive primitive, uint32_t first_vertex, uint32_t count) override;
    long draw_indexed(GpuPrimitive primitive, int32_t base_vertex, uint32_t min_index, uint32_t vertex_count,
                      uint32_t first_index, uint32_t count) override;
    long draw_from_memory(GpuPrimitive primitive, uint32_t count, const void* vertices, uint32_t stride) override;
    long draw_indexed_from_memory(GpuPrimitive primitive, uint32_t min_index, uint32_t vertex_count, uint32_t count,
                                  const void* indices, uint32_t index_format, const void* vertices,
                                  uint32_t stride) override;
    long begin_scene() override;
    long end_scene() override;
    long clear(uint32_t rect_count, const GpuRect* rects, uint32_t flags, uint32_t colour, float z,
               uint32_t stencil) override;
    long present() override;
    void set_gamma_ramp(const GpuGammaRamp& ramp) override;
    long test_cooperative_level() override;
    long save_surface_jpeg(const char* file, GpuSurface* surface) override;

protected:
    long send_render_state(GpuRenderState state, uint32_t value) override;
    long send_stage_state(uint32_t stage, GpuStageState state, uint32_t value) override;
    long send_sampler_state(uint32_t sampler, GpuSamplerState state, uint32_t value) override;
    long send_texture(uint32_t stage, GpuTexture* texture) override;
    long send_vertex_format(uint32_t fvf) override;
    long send_pixel_shader(GpuPixelShader* shader) override;
    long send_pixel_constants(uint32_t first, const float* values, uint32_t count) override;
    long send_vertex_shader(GpuVertexShader* shader) override;
    long send_vertex_constants(uint32_t first, const float* values, uint32_t count) override;
    long send_material(const GpuMaterial& material) override;
    long send_light(uint32_t index, const GpuLight& light) override;
    long send_light_enabled(uint32_t index, bool on) override;
    long send_transform(GpuTransform transform, const float* matrix) override;
    long send_viewport(const GpuViewport& viewport) override;
    long send_save_state(void** api) override;
    long send_restore_state(void* api) override;
    uint32_t send_release_saved_state(void* api) override;
};
} // namespace render::metal
