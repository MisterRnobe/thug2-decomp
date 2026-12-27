#pragma once
#include <algorithm>
#include <span>
#include <vector>

namespace render::mobile {
// Selection is done in source order. The draw order can differ, but the
// receiver list must keep that original order for projected shadows.
struct PassQueue {
    struct DepthItem {
        unsigned index;
        float depth;
        unsigned unused;
    };
    std::vector<unsigned> receivers, draws;
    std::vector<DepthItem> sorted;
    std::vector<unsigned char> mask;

    void start(unsigned count, bool all)
    {
        receivers.clear();
        draws.clear();
        sorted.clear();
        mask.assign(count, all);
    }
    void select(unsigned i, float depth, float nearLimit)
    {
        receivers.push_back(i);
        mask[i] = nearLimit <= 0 || depth <= nearLimit ? 1 : depth > nearLimit ? 2 : 0;
    }
    void opaque(std::span<const unsigned> order, bool split)
    {
        for (unsigned bucket = 1; bucket <= (split ? 2u : 1u); ++bucket) {
            if (order.empty()) {
                for (auto i : receivers)
                    if (mask[i] == bucket)
                        draws.push_back(i);
            } else {
                for (auto i : order)
                    if (mask[i] == bucket)
                        draws.push_back(i);
            }
        }
    }
    template<class Sort>
    void transparent(unsigned first, unsigned end, Sort sort)
    {
        for (auto i : receivers)
            if (i < first)
                draws.push_back(i);
        if (sorted.size() > 1)
            sort(std::span(sorted));
        for (auto item : sorted)
            draws.push_back(item.index);
        for (auto i : receivers)
            if (i >= end)
                draws.push_back(i);
    }
};
} // namespace render::mobile
