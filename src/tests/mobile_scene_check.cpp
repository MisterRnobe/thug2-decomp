#include "render_mobile/visibility.h"
#include "render_mobile/gles/layer_shader.h"
#include <cmath>
#include "render_mobile/scene.h"
#include "render_mobile/world.h"
#include <cassert>
#include <cstring>

using namespace render::mobile;
struct Capture final : Backend {
    std::vector<unsigned> residentCounts;
    std::vector<std::vector<uint16_t>> batches;
    unsigned begins{}, ends{}, resets{};
    bool available = true;
    std::vector<size_t> uploaded;
    void preload(std::span<Page> pages) override
    {
        uploaded.clear();
        for (auto& page : pages) {
            uploaded.push_back(page.vertex_count());
            assert(page.discard_uploaded(uploaded.back()));
            assert(page.vertices.capacity() == 0);
        }
    }
    bool begin(const View&) override
    {
        ++begins;
        return available;
    }
    void draw(unsigned, const Page& page, const Material&, std::span<const uint16_t> visible, Range resident) override
    {
        residentCounts.push_back(resident.count);
        if (resident.count) {
            assert(visible.data() == page.indices.data() + resident.first);
            assert(visible.size() == resident.count);
        }
        for (auto index : visible)
            assert(index < page.vertex_count());
        batches.emplace_back(visible.begin(), visible.end());
    }
    void end() override { ++ends; }
    void reset() override { ++resets; }
};
int main()
{
    // Reflected passes consume normals instead of ordinary texture coordinates.
    Layers layers{};
    for (unsigned count = 1; count <= layers.size(); ++count) {
        auto passes = std::span(layers).first(count);
        const auto plain = layer_key(passes);
        assert(layer_shader(passes).fragment.find("discard") == std::string::npos);
        layers[0].surface.alphaRef = 1;
        const auto tested = layer_key(passes);
        assert(tested != plain);
        assert(layer_shader(passes).fragment.find("discard") != std::string::npos);
        // Opaque textures still need a cutoff when vertex alpha participates.
        assert(tested == layer_key(passes, true));
        assert(layer_shader(passes, true).fragment.find("discard") != std::string::npos);
        layers[0].surface.textureAlpha = true;
        const auto opaqueKey = layer_key(passes, true);
        assert(opaqueKey != layer_key(passes));
        assert(layer_shader(passes, true).fragment.find("discard") == std::string::npos);
        assert(layer_shader(passes).fragment.find("discard") != std::string::npos);
        layers[0].surface.alphaRef = 255;
        assert(opaqueKey == layer_key(passes, true));
        layers[0].surface.alphaRef = 0;
        assert(opaqueKey == layer_key(passes));
        assert(layer_shader(passes).fragment == layer_shader(passes, true).fragment);
        layers[0].surface.textureAlpha = false;
        layers[0].surface.alphaRef = 128;
        assert(tested == layer_key(passes));
        layers[0].surface.alphaRef = 0;
        assert(layer_shader(passes).vertex.find("reflect(") == std::string::npos);
        for (unsigned i = 0; i < count; ++i) {
            layers[i].reflection = true;
            const auto key = layer_key(passes);
            assert(key != plain);
            auto shader = layer_shader(passes);
            assert(shader.vertex.find("reflect(") != std::string::npos);
            assert(shader.vertex.find("attribute vec3 uv" + std::to_string(i)) != std::string::npos);
            layers[i].reflection = false;
            layers[i].surface.textureAlpha = true;
            assert(key != layer_key(passes));
            layers[i].surface.textureAlpha = false;
        }
    }
    // A single GL texture used with repeat and clamp in the same draw.
    layers[0].surface.texture = layers[1].surface.texture = 1;
    layers[0].surface.repeatU = layers[1].surface.repeatV = true;
    layers[2].surface.texture = 2;
    const auto key = layer_key(layers);
    resolve_wrap(layers);
    assert(key != layer_key(layers));
    assert(!layers[0].clampU && layers[0].clampV && layers[1].clampU && !layers[1].clampV);
    assert(layers[0].surface.repeatV && layers[1].surface.repeatU);
    assert(!layers[2].surface.repeatU && !layers[2].surface.repeatV);
    assert(layer_shader(layers).fragment.find("clamp(coord1") != std::string::npos);

    Material fixed{};
    fixed.blend = Blend::FixedAlpha;
    auto other = fixed;
    other.factor = 128;
    assert(fixed != other);

    Visibility tree;
    std::vector<Bounds> bounds;
    for (int count : {0, 1, 8, 9, 1025, 0}) {
        bounds.resize(count);
        for (int i = 0; i < count; ++i)
            bounds[i] = {{float(i * 11), float(i % 19), float(i % 23)}, float(i % 31)};
        if (count)
            bounds.back().radius = -1;
        tree.build(bounds);
        for (int camera = -100; camera < 12000; camera += 57) {
            std::vector<int> seen(count);
            auto intersects = [&](const Bounds& b, unsigned) {
                float x = b.centre[0] - camera, y = b.centre[1], z = b.centre[2];
                return x * x + y * y + z * z <= (120 + b.radius) * (120 + b.radius);
            };
            tree.visit(intersects, [&](unsigned i) {
                assert(i < seen.size());
                ++seen[i];
            });
            int emitted = 0;
            for (int i = 0; i < count; ++i) {
                assert(seen[i] <= 1);
                if (bounds[i].radius < 0 || intersects(bounds[i], 1))
                    assert(seen[i] == 1);
                emitted += seen[i];
            }
            if (count == 1025)
                assert(emitted < 100);
        }
    }
    std::array<Vertex, 4> vertices{};
    vertices[2].bgra = 0x12345678;
    uint16_t strip[] = {0, 1, 2, 3, 3, 2, 2, 1, 0};
    MeshView mesh{{reinterpret_cast<const uint8_t*>(vertices.data()), sizeof(vertices)}, strip, 4, 24, 12, 16};
    Page page;
    Range range{};
    assert(page.append(mesh, range));
    assert(page.vertices[2].bgra == 0x12345678);
    assert((page.indices == std::vector<uint16_t>{0, 1, 2, 2, 1, 3, 2, 1, 0}));
    strip[2] = 4;
    assert(!page.append(mesh, range));
    assert(page.indices.size() == 9 && page.vertex_count() == 4);
    strip[2] = 2;
    // A failed or partial transfer cannot retire the staging buffer.
    assert(!page.discard_uploaded(3));
    assert(page.pending(2).size() == 2 && page.pending(2)[0].bgra == 0x12345678);
    assert(page.discard_uploaded(4) && page.vertices.capacity() == 0);
    assert(page.append(mesh, range));
    assert(page.vertex_count() == 8 && page.pending(4).size() == 4);
    assert(page.pending(0).empty() && page.pending(9).empty());
    assert(page.pending(6)[0].bgra == 0x12345678 && page.indices[range.first] == 4);
    assert(!page.discard_uploaded(4) && page.discard_uploaded(8));
    assert(page.append(mesh, range) && page.indices[range.first] == 8);
    Capture driver;
    Scene scene(driver);
    Source source{.count = mesh.count};
    Material mat{};
    assert(scene.prepare(1, source, mesh));
    assert(scene.prepare(1, source, mesh));
    scene.preload();
    assert(driver.uploaded == std::vector<size_t>{4});
    assert(stats.compiled == 1 && !driver.begins && driver.batches.empty());
    assert(!scene.submit(2, source, mesh, mat, {}));
    assert(scene.prepare(2, source, mesh));
    scene.preload();
    assert(scene.submit(1, source, mesh, mat, {}));
    assert(scene.submit(2, source, mesh, mat, {}));
    mat.texture = 1;
    assert(scene.submit(1, source, mesh, mat, {}));
    scene.finish();
    assert(driver.begins == 1 && driver.ends == 1 && driver.batches.size() == 2);
    assert(driver.batches[0].size() == 18 && driver.batches[0][9] == 4);
#ifdef IPAD_STATIC_EBO
    assert(driver.residentCounts[0] == 18 && driver.residentCounts[1] == 9);
#endif
    scene.preload();
    assert(driver.uploaded == std::vector<size_t>{8});
    assert(stats.compiled == 2 && stats.accepted == 3);
    ++source.vertices;
    vertices[2].uv[1] = 1.f;
    assert(!scene.submit(1, source, mesh, mat, {}));
    assert(stats.deferred == 2 && stats.compiled == 2);
    assert(scene.prepare(1, source, mesh));
    scene.preload();
    assert(scene.submit(1, source, mesh, mat, {}));
    scene.reset();
    assert(driver.batches.back().front() == 8 && driver.resets == 1);
    driver.available = false;
    assert(!scene.submit(1, source, mesh, mat, {}));
    scene.finish();
    assert(driver.ends == 2);

    driver.available = true;
    driver.batches.clear();
    mat.blend = Blend::Alpha;
    assert(scene.submit(1, source, mesh, mat, {}));
    mat.writeDepth = false;
    assert(scene.submit(2, source, mesh, mat, {}));
    mat.blend = Blend::Add;
    assert(scene.submit(1, source, mesh, mat, {}));
    mat.blend = Blend::Alpha;
    assert(scene.submit(2, source, mesh, mat, {}));
    assert(scene.submit(1, source, mesh, mat, {}));
    scene.finish();
    assert(driver.batches.size() == 4);
    assert(driver.batches[0].front() == 0 && driver.batches[1].front() == 4);
    assert(driver.batches[2].front() == 0 && driver.batches[3].front() == 4);
    assert(driver.batches[3].size() == 18 && driver.batches[3][9] == 0);
    assert(driver.residentCounts.back() == 0);
    // Hide the middle range. Keep a single batch without drawing its indices.
    assert(scene.submit(1, source, mesh, mat, {}));
    assert(scene.prepare(3, source, mesh));
    assert(scene.submit(3, source, mesh, mat, {}));
    scene.finish();
    assert(driver.residentCounts.back() == 0 && driver.batches.back().size() == 18);
    assert(driver.batches.back()[0] == 0 && driver.batches.back()[9] == 8);

    // Force a page boundary. An index revision must still invalidate the
    // old range even if none of the vertex attributes changed.
    scene.reset();
    std::vector<Vertex> arena(Page::capacity);
    auto large = mesh;
    large.count = Page::capacity;
    large.bytes = {reinterpret_cast<const uint8_t*>(arena.data()), arena.size()*sizeof(Vertex)};
    assert(scene.prepare(1, Source{.count = large.count}, large));
    assert(scene.prepare(2, source, mesh));
    scene.preload();
    assert((driver.uploaded == std::vector<size_t>{Page::capacity, 4}));
    ++source.indices;
    assert(scene.prepare(2, source, mesh));
    scene.preload();
    assert((driver.uploaded == std::vector<size_t>{Page::capacity, 8}));
    scene.reset();
    assert(scene.prepare(2, source, mesh));
    scene.preload();
    assert(driver.uploaded == std::vector<size_t>{4});

    // The level table keeps references while other meshes are prepared.
    const Scene::Entry* prepared = nullptr;
    assert(scene.prepare(2, source, mesh, &prepared));
    for (unsigned id = 3; id < 1024; ++id)
        assert(scene.prepare(id, source, mesh));
    scene.preload();
    assert(prepared && prepared->source == source);
    assert(scene.enqueue(*prepared, mat, {}));
    scene.finish();
    const auto direct = driver.batches.back();
    assert(scene.submit(2, source, mesh, mat, {}));
    scene.finish();
    assert(driver.batches.back() == direct);
    ++source.indices;
    assert(prepared->source != source);
    assert(!scene.submit(2, source, mesh, mat, {}));
    assert(scene.prepare(2, source, mesh));
    assert(prepared->source == source);
    scene.reset();
}
