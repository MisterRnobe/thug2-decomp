#include "engine/objects/dense_walk.h"
#include <cassert>
#include <memory>
#include <vector>

struct Hub {
    unsigned active{}, restart{};
    unsigned& walking() { return active; }
    unsigned& restart_walks() { return restart; }
};
struct Object {
    unsigned id, mask{};
    unsigned& visited_mask() { return mask; }
};

int main()
{
    Hub h;
    objects::DenseWalk<Hub,Object> order;
    Object a{1}, b{2}, c{3};
    auto removed = std::make_unique<Object>(Object{4});
    std::vector<Object*> list{&a,removed.get(),&b};
    auto enumerate = [&](auto emit){ for (auto* p : list) emit(p); };
    auto changed = [&]{ h.restart = ~0u; order.invalidate(&h); };
    std::vector<unsigned> seen;
    auto record = [&](Object* p){ seen.push_back(p->id); };
    order.walk(&h,enumerate,[&](Object* p){
        record(p);
        if (p==&a) {
            list = {&c,&b,&a};
            removed.reset();
            changed();
        } else if (p==&c) {
            list = {&a,&b,&c};
            changed();
        }
    });
    assert((seen==std::vector<unsigned>{1,3,2}));
    assert(h.walking()==0 && order.restarts==2 && order.matches(enumerate));
    auto builds = order.builds;
    seen.clear();
    order.walk(&h,enumerate,record);
    assert(order.builds==builds && (seen==std::vector<unsigned>{1,2,3}));
    list = {&b};
    changed();
    assert(!order.matches(enumerate));
    seen.clear();
    order.walk(&h,enumerate,record);
    assert((seen==std::vector<unsigned>{2}));
    list.clear();
    changed();
    order.walk(&h,enumerate,record);
    assert(order.matches(enumerate) && seen.size()==1);
}
