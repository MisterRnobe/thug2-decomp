#include "render_mobile/candidates.h"
#include <cassert>
#include <random>

namespace render { struct MeshRef { bool moved{}; }; }

int main()
{
    using namespace render;
    mobile::Candidates candidates;
    MeshRef pool[97]{};
    std::mt19937 rng(114);
    for (unsigned n : {0, 1, 31, 32, 33, 64, 4097, 17, 0}) {
        std::vector<MeshRef*> list;
        for (unsigned i = 0; i < n; ++i)
            list.push_back(&pool[rng() % 96]);
        for (auto& m : pool) m.moved = false;
        candidates.build(list);
        for (unsigned frame = 0; frame < 100; ++frame) {
            auto& m = pool[rng() % 97];
            m.moved = !m.moved;
            candidates.changed(&m);
            candidates.start();
            std::vector<bool> tree(n);
            for (unsigned j = 0; j < n / 4; ++j) {
                unsigned i = rng() % n;
                tree[i] = true;
                candidates.mark(i);
            }
            std::vector<unsigned> original, selected;
            for (unsigned i = 0; i < n; ++i)
                if (tree[i] || list[i]->moved) original.push_back(i);
            candidates.each([&](unsigned i) {
                assert(i < n && candidates.contains(i));
                if (tree[i] || list[i]->moved) selected.push_back(i);
            });
            assert(original == selected);
        }
    }
}
