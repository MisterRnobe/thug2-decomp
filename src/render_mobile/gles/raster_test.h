#pragma once
#include "platform/mesh_inventory.h"
#ifdef IPAD_RASTER_TEST
#include "material_shader.h"
#endif
namespace render::raster_test {
// One paired comparison per launch. Only the native world passes opt in.
enum Mode : unsigned { normal, base, flat, tiny, flatTiny, half, procedural, sharedTexture, switches, vertex, audit, resident, singlePool };
inline unsigned test{};
inline bool variant{};
inline bool constant() { return test==flatTiny || (test==flat && variant); }
// Keep the UV varyings, tint, alpha tests, and layer math live while
// removing all active samplers. Synthetic alpha changes pixel coverage.
inline bool noSamples() { return test==procedural && variant; }
inline bool simpleVertex() { return test==vertex && variant; }
inline bool alternateWorld() { return constant() || noSamples() || simpleVertex(); }
inline bool placeholder() { return test==switches || (test==sharedTexture && variant); }
inline bool shared() { return placeholder() && variant; }
inline unsigned commonName{};
inline bool worldBinding{};
inline constexpr char substitute[] =
    "#define texture2D(s,p) vec4(fract(p),0.5,0.75+0.25*fract((p).x))\n";
inline bool baseOnly() { return test==base && variant; }
inline bool tinyViewport() { return variant && (test==tiny || test==flatTiny); }
inline unsigned extent(unsigned size) {
    if (tinyViewport()) return 1;
    return variant && test==half ? (size+1)/2 : size;
}
inline constexpr char fragment[] =
    "precision mediump float; void main(){gl_FragColor=vec4(0.35,0.55,0.7,1.0);}";
inline const char* flatShader(){
#ifdef IPAD_FACADES
    if(island::inventory::ids)
        return "precision mediump float; uniform vec3 meshTag; void main(){gl_FragColor=vec4(meshTag,1.0);}";
#endif
    return fragment;
}
inline struct Counts {
    unsigned draws{}, elements{}, layered{}, multi{}, changed{};
    unsigned binds{}, worldBinds{}, created{}, failures{};
    unsigned requests{},one{},two{},four{},eight{},hits{},samplers{},units{};
    unsigned recent[8]{};
} counts;
inline bool pool() { return test==resident && variant; }
inline bool worldPool() { return pool() || (test==singlePool && variant); }
inline void request(unsigned id) {
    auto& c=counts;
    ++c.requests;
    unsigned n=0;
    while (n<8 && (!id || c.recent[n]!=id)) ++n;
    c.one+=n==0;
    c.two+=n<2;
    c.four+=n<4;
    c.eight+=n<8;
    for (unsigned i=n==8?7:n;i;i--) c.recent[i]=c.recent[i-1];
    c.recent[0]=id;
}
template<class Slots>
inline unsigned choose(const Slots& slots, unsigned id, unsigned pinned) {
    static unsigned clock{}, last[8]{};
    unsigned best=8;
    for (unsigned i=0;i<8;i++) {
        if (id && slots[i].known && slots[i].value==id) {
            best=i;
            ++counts.hits;
            break;
        }
        if (!(pinned & (1u<<i)) && (best==8 || last[i]<last[best])) best=i;
    }
    last[best]=++clock;
    return best;
}
inline void record(unsigned elements, unsigned layers=0) {
    ++counts.draws;
    counts.elements+=elements;
    counts.layered+=layers!=0;
    counts.multi+=layers>1;
    counts.changed+=variant && (test!=base || layers>1);
}
}
