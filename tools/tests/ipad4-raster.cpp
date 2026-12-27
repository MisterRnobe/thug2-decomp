#include <initializer_list>
#include "render_mobile/gles/raster_test.h"
#include <cassert>
using namespace render::raster_test;

int main() {
    for (unsigned id : {1,2,3,2,2,1,4,5,6,7,8,9,10,1}) request(id);
    assert(counts.requests==14 && counts.one==1 && counts.two==2 &&
           counts.four==3 && counts.eight==4);
    struct Slot { unsigned value; bool known; } slots[8]{};
    for (unsigned i=0;i<8;i++) {
        unsigned unit=choose(slots,i+1,0);
        assert(unit==i);
        slots[unit]={i+1,true};
    }
    assert(choose(slots,1,0)==0);
    assert(choose(slots,9,2)==2);
    assert(choose(slots,1,1)==0);
    for (test=base;test<=singlePool;++test) {
        for (bool enabled : {false,true}) {
            variant=enabled;
            assert(worldPool()==((test==resident || test==singlePool) && enabled));
            assert(pool()==(test==resident && enabled));
            assert(constant()==(test==flatTiny || (enabled && test==flat)));
            assert(baseOnly()==(enabled && test==base));
            assert(noSamples()==(enabled && test==procedural));
            assert(simpleVertex()==(test==vertex && enabled));
            assert(alternateWorld()==(constant() || noSamples() || simpleVertex()));
            assert(placeholder()==(test==switches || (test==sharedTexture && enabled)));
            assert(shared()==((test==sharedTexture || test==switches) && enabled));
            const unsigned width=extent(2048), height=extent(1536);
            if (enabled && (test==tiny || test==flatTiny))
                assert(width==1 && height==1);
            else if (enabled && test==half)
                assert(width==1024 && height==768);
            else
                assert(width==2048 && height==1536);
            counts={};
            record(3);
            record(4,1);
            record(5,2);
            assert(counts.draws==3 && counts.elements==12 && counts.layered==2 && counts.multi==1);
            assert(counts.changed==(enabled ? (test==base ? 1u : 3u) : 0u));
        }
    }
}
