#pragma once
#include "engine/gfx/gpu.h"
#include "platform/run_log.h"

namespace render::ui_targets {
// A target the renderer draws into for the UI: its texture, its depth surface, and what begin switched from.
constexpr std::array<GpuTransform, 3> kSavedTransforms{GpuTransform::kWorld, GpuTransform::kView,
                                                       GpuTransform::kProjection};
struct Target {
    Gpu& device;
    GpuTexture* texture = nullptr;
    GpuSurface* depth = nullptr;
    int size = 0;
    bool stencil = false; // (the depth format has one: cleared with it)
    bool failed_logged = false;
    bool active = false; // (between begin and end)
    GpuSurface* saved_target = nullptr;
    GpuSurface* saved_depth = nullptr;
    GpuViewport saved_viewport{};
    std::array<GpuMatrix, 3> saved_transforms{};
};

inline void release_target(Target* target)
{
    if (target->texture != nullptr) {
        target->device.release_texture(target->texture);
    }
    if (target->depth != nullptr) {
        target->device.release_surface(target->depth);
    }
    target->texture = nullptr;
    target->depth = nullptr;
    target->size = 0;
}

// The target made at `size` (kept when it already is); false (logged once, as `what`) when it can't be.
inline bool make_target(Target* target, int size, const char* what)
{
    if (target->texture != nullptr && target->size == size) {
        return true;
    }
    release_target(target);
    Gpu& device = target->device;
    uint32_t depth_format = gpu_value::kFormatD24S8;
    GpuSurface* game_depth = nullptr;
    if (device.depth_surface(&game_depth) == gpu_value::kResultOk && game_depth != nullptr) {
        GpuSurfaceDesc desc;
        if (device.surface_desc(game_depth, &desc) == gpu_value::kResultOk) {
            depth_format = desc.format;
        }
        device.release_surface(game_depth);
    }
    const auto side = static_cast<uint32_t>(size);
    long made = device.create_texture({.width = side,
                                       .height = side,
                                       .levels = 1,
                                       .usage = gpu_value::kUsageRenderTarget,
                                       .format = gpu_value::kFormatX8R8G8B8,
                                       .pool = gpu_value::kPoolDefault},
                                      &target->texture);
    if (made == gpu_value::kResultOk) {
        made = device.create_depth_surface({.width = side,
                                            .height = side,
                                            .format = depth_format,
                                            .samples = 0,
                                            .quality = 0,
                                            .lockable_or_discard = true},
                                           &target->depth);
    }
    if (made != gpu_value::kResultOk) {
        if (!target->failed_logged) {
            get_log("level editor UI: no %s of %d pixels (%08X)", what, size, static_cast<unsigned>(made));
        }
        target->failed_logged = true;
        release_target(target);
        return false;
    }
    target->size = size;
    target->stencil = depth_format == gpu_value::kFormatD24S8;
    return true;
}

// The target made the device's (what was there saved first), the viewport set; false when its level can't be had.
inline bool switch_to(Target* target, const GpuViewport& viewport)
{
    Gpu& device = target->device;
    GpuSurface* surface = nullptr;
    if (device.texture_surface(target->texture, 0, &surface) != gpu_value::kResultOk || surface == nullptr) {
        return false;
    }
    device.render_target(0, &target->saved_target);
    device.depth_surface(&target->saved_depth);
    device.get_viewport(&target->saved_viewport);
    for (std::size_t i = 0; i < kSavedTransforms.size(); ++i) {
        device.get_transform(core::at(kSavedTransforms, i), core::at(target->saved_transforms, i).data());
    }
    device.set_render_target(0, surface);
    device.release_surface(surface);
    device.set_depth_surface(target->depth);
    device.set_viewport(viewport);
    target->active = true;
    return true;
}

// What switch_to saved put back.
inline void switch_back(Target* target)
{
    if (!target->active) {
        return;
    }
    Gpu& device = target->device;
    if (target->saved_target != nullptr) {
        device.set_render_target(0, target->saved_target);
    }
    device.set_depth_surface(target->saved_depth);
    device.set_viewport(target->saved_viewport); // (after the target: setting one resets the viewport)
    for (std::size_t i = 0; i < kSavedTransforms.size(); ++i) {
        device.set_transform(core::at(kSavedTransforms, i), core::at(target->saved_transforms, i).data());
    }
    if (target->saved_target != nullptr) {
        device.release_surface(target->saved_target);
    }
    if (target->saved_depth != nullptr) {
        device.release_surface(target->saved_depth);
    }
    target->saved_target = target->saved_depth = nullptr;
    target->active = false;
}

inline void clear_target(const Target& target, uint32_t argb)
{
    target.device.clear(
        0, nullptr, gpu_value::kClearTarget | gpu_value::kClearDepth | (target.stencil ? gpu_value::kClearStencil : 0U),
        argb, 1.0F, 0);
}

inline GpuViewport square(int x, int y, int size)
{
    return {.x = static_cast<uint32_t>(x),
            .y = static_cast<uint32_t>(y),
            .width = static_cast<uint32_t>(size),
            .height = static_cast<uint32_t>(size),
            .min_z = 0.0F,
            .max_z = 1.0F};
}

} // namespace render::ui_targets
