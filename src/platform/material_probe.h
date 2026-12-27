#pragma once
namespace island::matprobe {
enum Mode : unsigned { off, colour, texture, modulate, base, half, noDiscard, original };
inline Mode selected=off, active=off;
inline bool requested;
inline unsigned worldCalls, elements, multi, cutoffs, halfBinds, fullBinds, compiled, created, oldPixels, newPixels;
inline void (*releaseCopies)();
inline unsigned worldVariant(){
    return (active<=modulate || active==noDiscard) ? unsigned(active) : 0;
}
inline unsigned layerVariant(){
    return active==base ? unsigned(base) : worldVariant();
}
inline void record(unsigned n,unsigned layers,bool alphaTest){
    if(active==off)return;
    ++worldCalls;elements+=n;multi+=layers>1;cutoffs+=alphaTest;
}
}
