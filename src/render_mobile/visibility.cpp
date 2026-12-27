#include "visibility.h"
#include <algorithm>
#include <cmath>
#include <numeric>
namespace render::mobile {
void Visibility::build(std::span<const Bounds> bounds)
{
    nodes.clear();
    order.resize(bounds.size());
    std::iota(order.begin(), order.end(), 0u);
    finite = std::partition(order.begin(), order.end(),
                            [&](unsigned i) {
                                const auto& b = bounds[i];
                                return b.radius >= 0 && std::isfinite(b.radius) &&
                                       std::all_of(b.centre.begin(), b.centre.end(),
                                                   [](float v) { return std::isfinite(v); });
                            }) -
             order.begin();
    if (finite)
        split(bounds, 0, finite);
}
void Visibility::split(std::span<const Bounds> bounds, unsigned first, unsigned count)
{
    auto lo = bounds[order[first]].centre, hi = lo;
    for (unsigned j = first; j < first + count; ++j) {
        auto& b = bounds[order[j]];
        for (unsigned k = 0; k < 3; ++k) {
            lo[k] = std::min(lo[k], b.centre[k] - b.radius);
            hi[k] = std::max(hi[k], b.centre[k] + b.radius);
        }
    }
    Bounds group{};
    unsigned axis = 0;
    for (unsigned k = 0; k < 3; ++k) {
        if (hi[k] - lo[k] > hi[axis] - lo[axis])
            axis = k;
        group.centre[k] = lo[k] * .5f + hi[k] * .5f;
    }
    for (unsigned j = first; j < first + count; ++j) {
        auto& b = bounds[order[j]];
        float d = 0;
        for (unsigned k = 0; k < 3; ++k) {
            float delta = group.centre[k] - b.centre[k];
            d += delta * delta;
        }
        group.radius = std::max(group.radius, std::sqrt(d) + b.radius);
    }
    group.radius += 1.f; // outward margin in game inches
    unsigned id = nodes.size();
    nodes.push_back({group, first, count, 0});
    if (count > 8) {
        auto begin = order.begin() + first;
        std::nth_element(begin, begin + count / 2, begin + count,
                         [&](unsigned a, unsigned b) { return bounds[a].centre[axis] < bounds[b].centre[axis]; });
        split(bounds, first, count / 2);
        split(bounds, first + count / 2, count - count / 2);
    }
    nodes[id].end = nodes.size();
}
} // namespace render::mobile
