#include "render_mobile/geometry_cpu.h"
#include "scene.h"
#include "world.h"

namespace render::mobile {
void Scene::flush()
{
#ifdef IPAD_RING_EBO
    // Keep offsets across vector growth. Preserve the material and page of each draw.
    const auto next = static_cast<unsigned>(visible.size());
    if (next == firstIndex) return;
    batches.push_back({current, material, {firstIndex, next - firstIndex}});
    firstIndex = next;
    ++stats.batches;
#else
    if (visible.empty() && !contiguous.count)
        return;
    const auto& page = pages[current];
    const auto indices = contiguous.count
        ? std::span<const uint16_t>(page.indices).subspan(contiguous.first, contiguous.count)
        : std::span<const uint16_t>(visible);
#ifdef IPAD_SIZE_PROBE
    size_probe::current.add(largest,0,true);
    largest = 0;
#endif
#ifdef IPAD_GEOMETRY_CPU_COMPARE
    auto& c = geometry_cpu::counts;
    ++c.batches;
    c.direct += contiguous.count != 0;
    c.indices += indices.size();
    c.borrowed += contiguous.count;
#endif
#ifdef IPAD_STATIC_EBO
    backend.draw(current, page, material, indices, contiguous);
#else
    backend.draw(current, page, material, indices, {});
#endif
    contiguous = {};
    ++stats.batches;
    visible.clear();
#endif
}
#ifdef IPAD_WORLD_ATLAS
// Original pages keep IDs 0..7, so both modes share the same visibility
// list and the same original page boundaries. Atlas pages use IDs 8..11.
std::span<Vertex> Scene::append_atlas(const MeshView& mesh,const Source& source,Entry& entry)
{
    if (pages.size()<8) pages.resize(8);
    if (pages.size()==8 || mesh.count>Page::capacity-pages.back().vertex_count()) {
        if (pages.size()>=12) return {};
        pages.emplace_back();
    }
    entry.page=unsigned(pages.size()-1);
    entry.source=source;
    if (!pages.back().append(mesh,entry.range)) return {};
    return std::span<Vertex>(pages.back().vertices).last(mesh.count);
}
#endif
bool Scene::prepare(uintptr_t id, const Source& source, const MeshView& mesh, const Entry** prepared)
{
    auto it = entries.find(id);
    if (it == entries.end() || it->second.source != source) {
        // Limit retained geometry on 32-bit devices. Source revisions make
        // buffer updates and recycled mesh addresses safe across levels.
#ifdef IPAD_WORLD_ATLAS
        if (!normalPages || mesh.count>Page::capacity-pages[normalPages-1].vertex_count()) {
            if (normalPages>=8) return false;
            if (++normalPages>pages.size()) pages.emplace_back();
        }
        const unsigned page=normalPages-1;
#else
        if (pages.empty() || mesh.count > Page::capacity - pages.back().vertex_count()) {
            if (pages.size() >= 8)
                return false;
            pages.emplace_back();
        }
        const unsigned page=unsigned(pages.size()-1);
#endif
        Range range{};
        if (!pages[page].append(mesh, range))
            return false;
        entries.insert_or_assign(id, Entry{source, page, range
#ifdef IPAD_SIZE_PROBE
            , size_probe::Box(std::span<const Vertex>(pages[page].vertices).last(mesh.count))
#endif
        });
        ++stats.compiled;
    }
    // Node addresses survive unordered_map rehashes. clear_levels() discards
    // all references before reset destroys the entries.
    if (prepared) *prepared = &entries.at(id);
    return true;
}
bool Scene::submit(uintptr_t id, const Source& source, const MeshView& mesh, const Material& surface, const View& view)
{
    auto it = entries.find(id);
    if (it == entries.end() || it->second.source != source) {
        // Never patch a preloaded VBO while the GPU may be reading it.
        // The caller flushes pending batches and submits a direct strip.
        if (preloaded) {
            ++stats.deferred;
            return false;
        }
        if (!prepare(id, source, mesh))
            return false;
        it = entries.find(id);
    }
    return enqueue(it->second, surface, view);
}
bool Scene::enqueue(const Entry& entry, const Material& surface, const View& view)
{
    if (!active) {
        if (!backend.begin(view))
            return false;
#ifdef IPAD_SIZE_PROBE
        projection.begin(view);
#endif
        active = true;
    }
    if (entry.page != current || surface != material)
        flush();
#ifdef IPAD_SIZE_PROBE
    const float pixels = projection.pixels(entry.box);
    largest = std::max(largest,pixels);
    size_probe::current.add(pixels,entry.range.count/3,false);
#endif
    current = entry.page;
    material = surface;
    const auto base = pages[current].indices.begin();
#ifndef IPAD_RING_EBO
    // A client draw can also borrow a span of page indices. Keep only offsets
    // until flush, since appending a mesh can reallocate the page. A gap or
    // reversal materializes the pending prefix in the original order.
    if (
#if defined(IPAD_SECTORS) || defined(IPAD_WALK_GROUP)
        !entry.sector &&
#endif
        geometry_cpu::enabled && visible.empty() &&
        (!contiguous.count || contiguous.first + contiguous.count == entry.range.first)) {
        if (!contiguous.count) contiguous.first = entry.range.first;
        contiguous.count += entry.range.count;
    } else {
        if (contiguous.count) {
            const auto first = base + contiguous.first;
            visible.insert(visible.end(), first, first + contiguous.count);
            contiguous = {};
        }
#endif
#if defined(IPAD_SECTORS) || defined(IPAD_WALK_GROUP)
        if (entry.sector)
            visible.insert(visible.end(),entry.sector->begin(),entry.sector->end());
        else
#endif
        {
            const auto start = base + entry.range.first;
            visible.insert(visible.end(), start, start + entry.range.count);
        }
#ifndef IPAD_RING_EBO
    }
#endif
    ++stats.accepted;
    return true;
}
void Scene::preload()
{
    if (!active && !pages.empty()) {
        backend.preload(pages);
        preloaded = true;
    }
}
void Scene::finish()
{
    if (!active)
        return;
    flush();
#ifdef IPAD_RING_EBO
    if (!visible.empty()) {
        backend.upload_indices(visible);
        for (const auto& batch : batches) {
            const auto r = batch.range;
            backend.draw(batch.page, pages[batch.page], batch.material,
                         std::span<const uint16_t>(visible).subspan(r.first, r.count), r);
        }
    }
    batches.clear();
    visible.clear();
    firstIndex = 0;
#endif
    backend.end();
    active = false;
}
void Scene::reset()
{
    finish();
    backend.reset();
    preloaded = false;
    pages.clear();
#ifdef IPAD_WORLD_ATLAS
    normalPages=0;
#endif
    entries.clear();
}
} // namespace render::mobile
