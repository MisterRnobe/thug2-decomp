#pragma once
#include <array>
#include <cstdint>

namespace render::gles {
// Premultiplied RGBA atlas and screen-space quads in logical display points.
struct ControlPage {
    struct Quad { float x, y, w, h, u, v, opacity; };
    unsigned width{}, height{}, version{}, count{};
    const uint8_t* pixels{};
    std::array<Quad, 16> quads{};
};
struct ControlOverlay {
    float width{}, height{};
    ControlPage buttons, status;
};
} // namespace render::gles
