#pragma once
#include <cstddef>
#include <vector>

// Diagnostic view of the priority list. No ownership or address changes.
// Only the outermost walk may use this cache. Nested walks keep their own bits.
namespace objects {
template<class Hub, class Object>
class DenseWalk {
    std::vector<Object*> order;
    Hub* owner{};
    bool dirty = true;
public:
    unsigned builds{}, restarts{};
    void invalidate(Hub* hub)
    {
        if (owner == hub) dirty = true;
    }

    template<class Enumerate>
    void prepare(Hub* hub, Enumerate enumerate)
    {
        if (owner == hub && !dirty) return;
        order.clear();
        enumerate([&](Object* p){ order.push_back(p); });
        owner = hub;
        dirty = false;
        ++builds;
    }

    template<class Enumerate>
    bool matches(Enumerate enumerate) const
    {
        std::size_t i = 0;
        bool ok = true;
        enumerate([&](Object* p){
            if (i>=order.size() || order[i]!=p) ok = false;
            ++i;
        });
        return ok && i==order.size();
    }

    template<class Enumerate, class Visit>
    void walk(Hub* hub, Enumerate enumerate, Visit visit)
    {
        constexpr unsigned bit = 1;
        hub->walking() |= bit;
        prepare(hub,enumerate);
        for (auto* p : order) p->visited_mask() &= ~bit;
        for (;;) {
            hub->restart_walks() &= ~bit;
            for (auto* p : order) {
                if (p->visited_mask() & bit) continue;
                p->visited_mask() |= bit;
                visit(p);
                // The callback may have deleted p or the next object.
                if (hub->restart_walks() & bit) break;
            }
            if (!(hub->restart_walks() & bit)) break;
            ++restarts;
            dirty = true;
            prepare(hub,enumerate);
        }
        hub->walking() &= ~bit;
    }
};
}
