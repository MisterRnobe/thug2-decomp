#pragma once
#include "platform/run_input.h"
#include "platform/isolate.h"
#include "platform/walk_profile.h"
#include "platform/walk_cache.h"
#include "game/rider/test_view.h"
#include <SDL3/SDL.h>
#include <cmath>
#include <fstream>
#include <vector>

namespace island {
struct BostonRun {
    struct Point {float x,y,z;};
    std::vector<Point> points;
    unsigned next{},lap{},start{},lastProgress{},waitUntil=240,initialErrors{};
    float best=1e9f,travel{};
    Point previous{};
    uint64_t since{};
    bool done{};

    void stop(const char* reason){
        run_input::release();
        walk_profile::active=false;
        walk_cache::timed=false;
        done=true;
        drive::on=true;
        SDL_Log("walk stop %s lap=%u next=%u",reason,lap,next);
    }
    bool load(){
        const char* base=SDL_GetBasePath();
        if(!base)return false;
        walk_cache::enabled=std::ifstream(std::string(base)+"BO.cache").good();
        std::ifstream in(std::string(base)+"BO.walk");
        Point p;
        while(in>>std::ws && !in.eof()){
            if(!(in>>p.x>>p.y>>p.z)||!std::isfinite(p.x+p.y+p.z)||points.size()>=256)return false;
            points.push_back(p);
        }
        return points.size()>=3 && points.front().x==points.back().x && points.front().z==points.back().z;
    }
    void step(unsigned frame,const void* rider,Point p){
        if(done || frame<waitUntil)return;
        if(!next){
            if(points.empty()&&!load())return stop("bad-route");
            drive::on=walk_cache::enabled || lap!=0;
            ++drive::epoch;
            auto a=points.front(),b=points[1];
            frontend::test_view::Vec3 actual{};
            auto why=frontend::test_view::jump_to({a.x,a.y+6,a.z},true,
                std::atan2(b.x-a.x,b.z-a.z)*57.29578f,&actual,false);
            if(!why.empty())return stop("start-failed");
            SDL_Log("walk start %u %u %.1f %.1f %.1f",lap,unsigned(points.size()),actual.x,actual.y,actual.z);
            next=1;
            waitUntil=frame+60;
            start=0;
            return;
        }
        if(!start){
            start=lastProgress=frame;
            best=1e9f;
            travel=0;
            previous=p;
            initialErrors=errors;
            drive::counts={};
            swaps=0;
            walk_profile::start();
            walk_cache::begin(lap);
            since=SDL_GetTicksNS();
        }
        float moved=std::hypot(p.x-previous.x,p.z-previous.z);
        if(moved>100 || p.y< -150 || p.y>500)return stop("discontinuity");
        previous=p;
        travel+=moved;
        for(;;){
            auto a=points[next];
            float dx=a.x-p.x,dz=a.z-p.z,d=std::hypot(dx,dz);
            if(d>(next+1==points.size()?24.f:44.f)||std::abs(a.y-p.y)>60){
                if(d<best-6){lastProgress=frame;best=d;}
                if(frame-lastProgress>150 || frame-start>9000 || d<.01f)return stop("stuck");
                auto& sample=walk_profile::current;
                sample.tick=frame-start;sample.goal=next;
                walk_cache::slot=sample.tick/3;
                sample.x=p.x;sample.y=p.y;sample.z=p.z;
                run_input::x=dx/d;run_input::z=dz/d;run_input::owner=rider;
                if((frame-start)%120==0 || frame-lastProgress==140)
                    SDL_Log("walk at %u %u %u %.1f %.1f %.1f %.1f",lap,frame-start,next,p.x,p.y,p.z,d);
                return;
            }
            SDL_Log("walk hit %u %u %u %.1f %.1f %.1f",lap,next,frame-start,p.x,p.y,p.z);
            lastProgress=frame;best=1e9f;
            if(++next==points.size())break;
        }
        run_input::release();
        auto& c=drive::counts;
        SDL_Log("walk lap %u %u %u %.3f %.2f %u %u %u %u %u",lap,frame-start,swaps,
                (SDL_GetTicksNS()-since)*1e-6,travel*.0254f,c.passes,c.switched,c.uploads,c.overflow,errors-initialErrors);
        walk_profile::finish(lap);
        if(walk_cache::timed){
            namespace wc=walk_cache;
            wc::timed=false;
            SDL_Log("cache lap %u poses %u verified %u differences %u hits %u misses %u groups %u saved %u",
                    lap,wc::poses,wc::verified,wc::differences,wc::hits,wc::misses,wc::grouped,wc::saved);
        }
        if(++lap==(walk_cache::enabled?5u:2u))return stop("complete");
        waitUntil=frame+35;
        next=0;
    }
};
}
