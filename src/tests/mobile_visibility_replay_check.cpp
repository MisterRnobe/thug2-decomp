#include "render_mobile/visibility_replay.h"
#include <cassert>
#include <numeric>
#include <random>

int main()
{
    render::mobile::VisibilityReplay replay;
    std::mt19937 rng(43);
    for (unsigned count : {0, 1, 31, 32, 33, 63, 64, 65, 4097, 0, 75}) {
        for (unsigned density : {0, 1, 20, 100}) {
            replay.start(count);
            for (unsigned i = 0; i < count; ++i)
                if (rng() % 100 < density) replay.emitted.push_back(i);
            std::shuffle(replay.emitted.begin(), replay.emitted.end(), rng);
            if (!replay.emitted.empty()) replay.emitted.push_back(replay.emitted.front());
            replay.full_scan([](unsigned) { return false; });
            replay.bit_scan();
            assert(replay.sparse == replay.original);
            if (count && !density) {
                replay.full_scan([&](unsigned i) { return i == count-1; });
                assert(replay.original.size() == 1 && replay.sparse.empty());
            }
        }
    }
}
