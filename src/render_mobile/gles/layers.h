#pragma once
#include "render_mobile/geometry.h"
namespace render::mobile {
struct Layer {
    Material surface{};
    std::array<float, 4> transform{1, 0, 0, 0};
    unsigned mode{};
    bool reflection{}, zeroUv{};
    bool clampU{}, clampV{};
    bool operator==(const Layer&) const = default;
};
using Layers = std::array<Layer, 4>;
// ES2 stores wrap on the image. Use repeat where any pass needs it and
// emulate clamp at the outer texel centres on the other passes.
inline void resolve_wrap(std::span<Layer> layers)
{
    for (auto& layer : layers) {
        for (const auto& peer : layers) {
            if (layer.surface.texture != peer.surface.texture)
                continue;
            layer.clampU |= !layer.surface.repeatU && peer.surface.repeatU;
            layer.clampV |= !layer.surface.repeatV && peer.surface.repeatV;
        }
    }
    for (auto& layer : layers) {
        layer.surface.repeatU |= layer.clampU;
        layer.surface.repeatV |= layer.clampV;
    }
}
struct StaticSlice;
bool draw_layers(const View& view, const MeshView& mesh, std::span<const Layer> layers, bool mayJoin = false, const StaticSlice* slice = nullptr);
void finish_layers();
#ifdef IPAD_PREWARM
bool warm_layers(const View&, std::span<const Layer>);
#endif
void reset_layers();
void bind_blend(Blend mode, uint8_t factor = 0);
#ifdef IPAD_RASTER_TEST
unsigned bind_resident(const Material&, unsigned pinned);
#endif
void bind_image(const Material& material);
} // namespace render::mobile
