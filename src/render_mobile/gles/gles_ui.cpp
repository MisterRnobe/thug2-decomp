#include "gles_state.h"
#include "state_cache.h"
#include <SDL3/SDL.h>
#include "backends/imgui_impl_opengl3.h"
#include "engine/gfx/ui_backend.h"
#include "engine/gfx/ui_render_target.h"
#include "gpu_metal/metal_formats.h"
#include "backends/imgui_impl_sdl3.h"
#include <cstring>

namespace render::gles {
namespace {
UiTextureId image_id(GpuTexture* texture)
{
    if (!texture)
        return 0;
    invalidate_draw_state();
    upload(*texture->image);
    return texture->image->texture;
}
class GlesUi final : public UiBackend {
    ui_targets::Target offscreen_{gpu()}, atlas_{gpu()};
    uint32_t generation_ = 1;
    std::map<UiTextureId, GpuTexture*> images_;

public:
    UiStart start(SDL_Window* window) override
    {
        if (!state().made)
            return UiStart::kNoDevice;
        if (!ImGui_ImplSDL3_InitForOpenGL(window, SDL_GL_GetCurrentContext()))
            return UiStart::kWindowRefused;
        ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual, nullptr, 0);
        if (!ImGui_ImplOpenGL3_Init("#version 100")) {
            ImGui_ImplSDL3_Shutdown();
            return UiStart::kDeviceRefused;
        }
        return UiStart::kStarted;
    }
    const char* describe() const override { return "SDL3 and GLES2"; }

    bool process_event(const SDL_Event* e) override { return ImGui_ImplSDL3_ProcessEvent(e); }
    void new_frame() override
    {
        invalidate_draw_state();
        glstate::reset();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
    }
    void render_draw_data(ImDrawData* data) override
    {
        invalidate_draw_state();
        glstate::reset();
        use_target();
        ImGui_ImplOpenGL3_RenderDrawData(data);
        glstate::reset();
    }
    void invalidate_device_objects() override
    {
        invalidate_draw_state();
        glstate::reset();
        ImGui_ImplOpenGL3_DestroyDeviceObjects();
    }
    UiTextureId create_texture(int width, int height, UiPixelLayout layout, const void* bytes,
                               UiRowLayout rows) override
    {
        if (width <= 0 || height <= 0 || !bytes)
            return 0;
        const auto format = layout == UiPixelLayout::kBgra32 ? gpu_value::kFormatA8R8G8B8 : gpu_value::kFormatDxt1;
        const auto plan = render::metal::format_layout(format);
        const size_t pitch = render::metal::blocks(width, plan) * plan.source_bytes;
        if (rows.rows != render::metal::blocks(height, plan) || rows.row_bytes_ < 0 || size_t(rows.row_bytes_) < pitch)
            return 0;
        GpuTexture* texture = nullptr;
        if (gpu().create_texture({.width = uint32_t(width), .height = uint32_t(height), .levels = 1, .format = format},
                                 &texture) < 0)
            return 0;
        GpuLockedRect locked;
        if (gpu().lock_texture(texture, 0, &locked, nullptr, 0) < 0) {
            gpu().release_texture(texture);
            return 0;
        }
        for (int y = 0; y < rows.rows; ++y) {
            std::memcpy(static_cast<uint8_t*>(locked.bits) + size_t(y) * locked.pitch,
                        static_cast<const uint8_t*>(bytes) + size_t(y) * rows.row_bytes_, pitch);
        }
        if (gpu().unlock_texture(texture, 0) < 0) {
            gpu().release_texture(texture);
            return 0;
        }
        const auto id = image_id(texture);
        images_.emplace(id, texture);
        return id;
    }
    void release_texture(UiTextureId id) override
    {
        auto it = images_.find(id);
        if (it != images_.end()) {
            gpu().release_texture(it->second);
            images_.erase(it);
        }
    }
    UiTextureId texture_id(GpuTexture* texture) override { return image_id(texture); }
    bool begin_offscreen(int size, colour::Packed colour) override
    {
        if (offscreen_.active || atlas_.active || size <= 0 || !state().made ||
            !make_target(&offscreen_, size, "preview") || !switch_to(&offscreen_, ui_targets::square(0, 0, size)))
            return false;
        clear_target(offscreen_, colour.value());
        return true;
    }
    void end_offscreen() override { switch_back(&offscreen_); }
    UiTextureId offscreen_texture() override { return image_id(offscreen_.texture); }
    void free_offscreen() override
    {
        end_offscreen();
        release_target(&offscreen_);
    }
    bool begin_atlas_cell(int total, int x, int y, int size, colour::Packed colour) override
    {
        if (!state().made || atlas_.active || offscreen_.active || size <= 0 || size > total || x < 0 || y < 0 ||
            x > total - size || y > total - size)
            return false;
        const bool fresh = atlas_.size != total;
        if (fresh && atlas_.texture)
            ++generation_;
        if (!make_target(&atlas_, total, "atlas") || !switch_to(&atlas_, ui_targets::square(0, 0, total)))
            return false;
        if (fresh)
            clear_target(atlas_, 0xff2a2c30);
        gpu().set_viewport(ui_targets::square(x, y, size));
        clear_target(atlas_, colour.value());
        return true;
    }
    void end_atlas_cell() override { switch_back(&atlas_); }
    UiTextureId atlas_texture() override { return image_id(atlas_.texture); }
    uint32_t atlas_generation() override { return generation_; }
    void free_atlas() override
    {
        end_atlas_cell();
        if (atlas_.texture)
            ++generation_;
        release_target(&atlas_);
    }
};
} // namespace
UiBackend& ui_backend()
{
    static GlesUi ui;
    return ui;
}
} // namespace render::gles
