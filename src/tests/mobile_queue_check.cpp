#include "render_mobile/pass_queue.h"

#include <array>
#include <cassert>
#include <limits>

using render::mobile::PassQueue;

int main()
{
    PassQueue q;
    q.start(6, false);
    q.select(0, 900, 600);
    q.select(2, 600, 600);
    q.select(3, 10, 600);
    q.select(4, std::numeric_limits<float>::quiet_NaN(), 600);
    q.select(5, 800, 600);
    const std::array<unsigned, 6> order{5, 1, 3, 0, 2, 4};
    q.opaque(order, true);
    assert((q.draws == std::vector<unsigned>{3, 2, 5, 0}));
    assert((q.receivers == std::vector<unsigned>{0, 2, 3, 4, 5}));

    q.start(7, false);
    for (unsigned i : {0, 2, 3, 5, 6})
        q.select(i, 0, 0);
    q.sorted = {{2, 100, 0}, {3, 20, 0}, {5, 50, 0}};
    q.transparent(2, 6, [](auto items) {
        std::sort(items.begin(), items.end(), [](auto a, auto b) { return a.depth < b.depth; });
    });
    assert((q.draws == std::vector<unsigned>{0, 3, 5, 2, 6}));
    assert((q.receivers == std::vector<unsigned>{0, 2, 3, 5, 6}));

    q.start(5000, true);
    for (unsigned i = 0; i < 5000; ++i)
        q.select(i, 0, 0);
    q.opaque({}, false);
    assert(q.draws == q.receivers && q.draws.size() == 5000);
    q.start(0, false);
    q.transparent(0, 0, [](auto) { assert(false); });
    assert(q.draws.empty() && q.receivers.empty() && q.sorted.empty());
}
