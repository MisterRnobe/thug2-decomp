#define IPAD_ORDER_PROBE
#define IPAD_RESIDENCY_AUDIT
#include "render_mobile/gles/order_probe.h"
#include <cassert>
using namespace render::mobile;
int main() {
    using namespace order_probe;
    residency::active = true;
    Material m{};
    m.blend=Blend::Replace;
    Probe p;
    p.begin();
    p.tag(0,true,-1,0);
    p.tag(0,true,1,0);
    p.tag(0,true,100,0);
    p.draw(0,m);
    assert(current.splits==1 && !current.adjacent);
    p.tag(0,true,900,0);
    p.draw(1,m);
    assert(current.adjacent==1 && current.regional==1);
    p.tag(0,true,1300,0);
    p.draw(0,m);
    assert(current.adjacent==2 && current.regional==1);
    p.interrupt(true);
    p.tag(0,true,1300,0);
    p.draw(1,m);
    m.texture++;
    p.tag(0,true,1300,0);
    p.draw(0,m);
    p.begin();
    p.tag(0,true,1300,0);
    p.draw(1,m);
    assert(current.adjacent==2 && current.regional==1 && current.splits==1);
    p.tag(0,false,1300,0);
    p.draw(0,m);
    assert(current.adjacent==3 && current.regional==1 && current.eligible==6);
}
