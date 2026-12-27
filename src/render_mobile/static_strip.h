#pragma once
#include "scene.h"
#include "strip_batch.h"
#include <deque>
#include <cstring>

namespace render::mobile {
inline bool omit_normal(MeshView& mesh, std::vector<uint8_t>& scratch)
{
    if (mesh.colour != 24 || mesh.uv != 28 || mesh.stride < 36 ||
        (mesh.stride - 28) % 8 || mesh.count > mesh.bytes.size() / mesh.stride)
        return false;
    const unsigned stride = mesh.stride - 12;
    scratch.resize(size_t(mesh.count) * stride);
    for (size_t i = 0; i < mesh.count; ++i) {
        const auto* in = mesh.bytes.data() + i * mesh.stride;
        auto* out = scratch.data() + i * stride;
        std::memcpy(out, in, 12);
        std::memcpy(out + 12, in + 24, stride - 12);
    }
    mesh.bytes = scratch;
    mesh.stride = stride;
    mesh.colour = 12;
    mesh.uv = 16;
    return true;
}

// Offsets refer to an immutable strip built in level order. Each original
// strip starts at an even index, after its degenerate connector.
struct StaticSlice {
    const StripBatch* page{};
    unsigned first{}, end{};
    Source source{};
#ifdef THUG2_RESIDENT_STRIPS
    unsigned vertexBuffer{}, indexBuffer{}, vertexOffset{}, indexOffset{};
#endif
#ifdef IPAD_RESIDENCY_AUDIT
    bool skippedSolo{};
#endif
#ifdef IPAD_LAYER_UV16
    bool fixedUV{};
#endif
#ifdef IPAD_LAYER_GAPS
    bool opaquePass{};
#endif
    MeshView mesh() const {
        auto result = page->mesh();
        result.strip = result.strip.subspan(first, end - first);
        return result;
    }
    bool extend(const StaticSlice& next) {
        if (!page || page != next.page || next.first != end + 2 + (end & 1)) return false;
        end = next.end;
        return true;
    }
};
// Assemble only visible runs from one immutable vertex page. Keep the last
// run contiguous so the common no-gap path never copies any indices.
struct VisibleStrips {
    std::vector<uint16_t> indices;
    void append(std::span<const uint16_t> strip) {
        if (!indices.empty()) {
            const auto last = indices.back();
            if (indices.size() & 1) indices.push_back(last);
            indices.push_back(last);
            indices.push_back(strip.front());
        }
        indices.insert(indices.end(), strip.begin(), strip.end());
    }
    bool bridge(StaticSlice& run, const StaticSlice& next) {
        if (!run.page || run.page != next.page || run.end >= next.first)
            return false;
        append(run.mesh().strip);
        run = next;
        return true;
    }
    MeshView finish(const StaticSlice& run) {
        auto view = run.mesh();
        if (!indices.empty()) {
            append(view.strip);
            view.strip = indices;
        }
        return view;
    }
};
struct StaticStrips {
    std::deque<StripBatch> pages;
    std::vector<StaticSlice> slices;
#ifdef THUG2_RESIDENT_STRIPS
    unsigned buffers[2]{};
    void upload();
    void release();
#endif
    void build(std::span<MeshRef* const> list, std::span<const unsigned> order);
    bool add(unsigned index, const MeshView& v, const Source& source, bool start) {
        if (start || pages.empty()) pages.emplace_back();
        auto& page = pages.back();
        if (!page.append(v, {})) return false;
        unsigned end = unsigned(page.mesh().strip.size());
        slices[index] = {&page, end - unsigned(v.strip.size()), end, source};
        return true;
    }
};
} // namespace render::mobile
