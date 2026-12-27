#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace render::mobile {
// Immutable input views are valid only for the duration of append().
struct MeshView {
    std::span<const uint8_t> bytes;
    std::span<const uint16_t> strip;
    unsigned count, stride, colour, uv;
};
struct Vertex {
    float position[3];
    uint32_t bgra;
    float uv[2];
};
static_assert(sizeof(Vertex) == 24);
struct Range {
    unsigned first, count;
};
struct Page {
    static constexpr unsigned capacity = 65535;
    // Indices address the whole VBO. Only its tail needs CPU storage once
    // the backend confirms a transfer. The VBO and page share reset lifetime.
    std::vector<Vertex> vertices;
    unsigned firstVertex{};
    unsigned vertex_count() const { return firstVertex + unsigned(vertices.size()); }
    std::span<const Vertex> pending(unsigned uploaded) const
    {
        if (uploaded < firstVertex || uploaded > vertex_count())
            return {};
        return std::span<const Vertex>(vertices).subspan(uploaded - firstVertex);
    }
    bool discard_uploaded(unsigned uploaded)
    {
        if (uploaded != vertex_count())
            return false;
        firstVertex = uploaded;
        std::vector<Vertex>().swap(vertices);
        return true;
    }
    std::vector<uint16_t> indices;
    bool append(const MeshView& mesh, Range& result);
};
// No engine, platform or graphics API types cross this boundary.
enum class Blend : uint8_t { Replace, Alpha, Add, Modulate, Multiply, Premultiplied, FixedAlpha, FixedSubtract, Brighten, Subtract };
inline constexpr bool subtractive(Blend mode) { return mode == Blend::FixedSubtract || mode == Blend::Subtract; }
struct Material {
    uintptr_t texture;
    std::array<float, 4> tint;
    bool repeatU, repeatV, twoSided, textureAlpha;
    uint8_t alphaRef{};
    Blend blend{};
    bool writeDepth{true};
    uint8_t factor{};
#ifdef IPAD_WALK_GROUP
    unsigned bias{};
#endif
    bool operator==(const Material&) const = default;
};
struct View {
    std::array<float, 16> world, view, projection;
    unsigned x, y, width, height;
    bool inverted;
};
class Backend {
public:
    // Pages can still grow as scripts replace geometry after loading.
    virtual void preload(std::span<Page> pages) = 0;
    virtual bool begin(const View& view) = 0;
    virtual void draw(unsigned page, const Page& geometry, const Material& material,
                      std::span<const uint16_t> visible, Range resident) = 0;
#ifdef IPAD_RING_EBO
    virtual void upload_indices(std::span<const uint16_t> indices) = 0;
#endif
    virtual void end() = 0;
    virtual void reset() = 0;

protected:
    ~Backend() = default;
};
} // namespace render::mobile
