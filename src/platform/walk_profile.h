#pragma once
#include "platform/isolate.h"
#include <array>
#include <cstdio>
#include <string>
#include <vector>

// Single-threaded Boston walk only. Keep the samples in RAM until the timer
// stops. Each bit identifies a visible, eligible mesh in the BO.far table.
namespace island::walk_profile {
struct Frame {
    unsigned tick{},goal{};
    float x{},y{},z{},cx{},cy{},cz{};
    uint64_t pre{},draw{},swap{},select{},opaque{},late{};
    unsigned issued{},sprites{},visible{},lateVisible{},replaced{},changes{},bytes{};
    std::array<unsigned char,497> ids{};
};
inline bool active;
inline Frame current;
inline std::vector<Frame> samples;
inline drive::Counters last;

inline void start(){
    samples.clear();
    samples.reserve(3000);
    current={};
    last={};
    active=true;
}
inline void record(uint64_t pre,uint64_t draw,uint64_t swap,uint64_t select,
                   uint64_t opaque,uint64_t late,unsigned issued,unsigned sprites,
                   unsigned visible,unsigned lateVisible){
    if(!active)return;
    auto& c=drive::counts;
    current.pre=pre;current.draw=draw;current.swap=swap;
    current.select=select;current.opaque=opaque;current.late=late;
    current.issued=issued;current.sprites=sprites;
    current.visible=visible;current.lateVisible=lateVisible;
    current.changes=c.switched-last.switched;
    current.bytes=c.bytes-last.bytes;
    for(int i=0;i<3;i++)current.replaced+=c.levels[i]-last.levels[i];
    last=c;
    samples.push_back(current);
    current.replaced=0;
    current.ids.fill(0);
}
inline void finish(unsigned lap){
    active=false;
    std::string log;
    log.reserve(samples.size()*900);
    for(auto& f:samples){
        char row[512];
        int n=std::snprintf(row,sizeof row,
            "walkframe %u %u %u %.2f %.2f %.2f %.2f %.2f %.2f %.4f %.4f %.4f %.4f %.4f %.4f %u %u %u %u %u %u %u ",
            lap,f.tick,f.goal,f.x,f.y,f.z,f.cx,f.cy,f.cz,f.pre*1e-6,f.draw*1e-6,f.swap*1e-6,
            f.select*1e-6,f.opaque*1e-6,f.late*1e-6,f.issued,f.sprites,f.visible,f.lateVisible,
            f.replaced,f.changes,f.bytes);
        if(n<0||size_t(n)>=sizeof row){++errors;return;}
        log.append(row,n);
        if(lap){
            constexpr char hex[]="0123456789abcdef";
            for(auto b:f.ids){log+=hex[b>>4];log+=hex[b&15];}
        }else log+='-';
        log+='\n';
    }
    std::fwrite(log.data(),1,log.size(),stderr);
}
}
