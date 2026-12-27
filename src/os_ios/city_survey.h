#pragma once
#include "boston_run.h"
#include "platform/mesh_inventory.h"
#include "platform/cube_visibility.h"
#include "platform/route_atlas.h"
#include "platform/bvh_probe.h"
#include "platform/packed_pvs.h"
#include "render_mobile/world.h"
#include "render_mobile/mobile_range.h"
#include "render_mobile/mobile_particles.h"
#include "engine/script/cscript.h"
#include <string>

namespace island::survey {
struct Leg { std::string name; float x,y,z,yaw; };
inline std::vector<Leg> legs;
inline std::string city, command;
// Exclusive diagnostic NO route. All comparisons retain the same CUB2 atlas.
inline bool profileNO=false;
inline void probeMode(const std::string& name){
    using namespace render::mobile_range;
    inventory::staticLimit=name.starts_with("Static60_")?60:name.starts_with("Static100_")?100:0;
    walk_cache::hideParticles=name.starts_with("Dust_");
    walk_cache::probe=name.starts_with("Shadow_") ? walk_cache::shadowsOff : walk_cache::control;
    seven::current=name.starts_with("World_") ? seven::noWorld : seven::base;
    requested=metres=name.starts_with("Near35_")?35:name.starts_with("Near60_")?60:0;
}
inline bool load(const char* root){
    std::ifstream in(std::string(root)+"city.route");
    if(!(in>>city) || city.size()>3 || city.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=std::string::npos)return false;
    Leg l;
    while(in>>l.name>>l.x>>l.y>>l.z>>l.yaw)legs.push_back(l);
    if(legs.empty() || !in.eof())return false;
    inventory::traceRoute=legs.front().name.starts_with("Trace_");
    if(legs.front().name.starts_with("Freeze_Inventory_Atlas_")){
        if(!atlas::load(root,city)){SDL_Log("atlas load failed");return false;}
        SDL_Log("atlas loaded %s %u %u",city.c_str(),unsigned(atlas::ids.size()),unsigned(atlas::keys.size()));
    }
    if(!atlas::active && city=="NO" && cube::load(root))SDL_Log("cube cells %u",unsigned(cube::rows.size()));
    bvh::active=city=="NO" && soc::ready && box_probe::ready &&
        (legs.front().name.starts_with("Freeze_Inventory_Tree_") ||
         legs.front().name.starts_with("Freeze_Inventory_Packed_") ||
         legs.front().name.starts_with("Freeze_Inventory_Flat_"));
    profileNO=city=="NO" && cube::active && !soc::ready && (legs.front().name.starts_with("Freeze_CostNO_") || legs.front().name.starts_with("Freeze_Inventory_CostNO_"));
    command="THUG2 -level "+city;
    render::mobile::lateWorld=false;
    SDL_Log("tour load %s %u",city.c_str(),unsigned(legs.size()));
    return true;
}
inline void step(unsigned frame,const void* rider,float x,float y,float z){
    using namespace render::mobile_particles;
    static unsigned i=0,age=0;
    static bool off=false;
    static float sx,sy,sz;
    if(seven::requested || inventory::requested)return;
    if(i==legs.size()){
        inventory::hideTraffic=false;
        if(profileNO)probeMode("");
        SDL_Log("tour done %s %u",city.c_str(),i);
        ++i;
    }
    if(frame<105 || i>=legs.size())return;
    if(frame==105 && city=="DJ")
        for(auto name:{"DJ_Spray","DJ_Spray1","DJ_Spray2","DJ_Spray3","DJ_Spray4"})
            SDL_Log("tour spray %s %d",name,!!script::spawn_script(name,nullptr));
    auto& l=legs[i];
    float rad=l.yaw*.017453293f;
    if(!age){
        inventory::traceLeg=i;
        run_input::release();
        cube::enabled=cube::active && off && !l.name.starts_with("Freeze_");
        if(soc::ready){
            cube::enabled=true;
            soc::enabled=!l.name.starts_with("Freeze_") && (off != l.name.starts_with("Reverse_"));
        }
        if(bvh::active){
            bvh::mode=l.name.find("Packed_TRG_")!=std::string::npos ? packed_pvs::mode :
                      l.name.find("Flat_TRG_")!=std::string::npos ? bvh::flatNeon :
                      l.name.find("Tree_TRG_")!=std::string::npos ? 1 :
                      l.name.find("Simd_TRG_")!=std::string::npos ? 2 :
                      l.name.find("Both_TRG_")!=std::string::npos ? 3 : 0;
            soc::enabled=!l.name.starts_with("Freeze_");
        }
        walk_cache::hideParticles=off && !cube::active;
        if(cube::active && !l.name.starts_with("Freeze_"))matprobe::selected=matprobe::noDiscard;
        atlas::enabled=atlas::active && (l.name.starts_with("Opt_") ||
            l.name.starts_with("Freeze_Inventory_Atlas_Focus_") ||
            l.name.starts_with("Freeze_SevenFocus_"));
        inventory::hideTraffic=atlas::enabled && city=="LA" && l.name.starts_with("Opt_NoTraffic_");
        if(inventory::traceRoute || atlas::active){
            walk_cache::hideParticles=true;
            matprobe::selected=matprobe::noDiscard;
        }
        if(profileNO){
            cube::enabled=true;
            probeMode(l.name);
        }
        frontend::test_view::Vec3 actual{};
        auto why=frontend::test_view::jump_to({l.x,l.y+12,l.z},true,l.yaw,&actual,false);
        SDL_Log("tour jump %u %d %s %.0f %.0f %.0f %d",i,int(off),l.name.c_str(),actual.x,actual.y,actual.z,why.empty());
        age=1;
        return;
    }
    run_input::x=std::sin(rad);run_input::z=std::cos(rad);run_input::owner=rider;
    if(l.name.starts_with("Freeze_")){
        walk_cache::hideParticles=true;
        if(age==46){
            SDL_Log("seven pose %s %.1f %.1f %.1f",l.name.c_str(),x,y,z);
            inventory::requested=l.name.starts_with("Freeze_Inventory_");
            seven::requested=!inventory::requested;
            arch::ready=true;
            run_input::release();
            age=0;
            ++i;
        }
        if(age)++age;
        return;
    }
    if(age==16){
        cube::attempts=cube::hits=cube::removed=0;
        packed_pvs::metrics={};
        atlas::passes=atlas::hits=atlas::directional=0;
        bvh::stats={};
        bvh::flatPasses=0;
        soc::frames=soc::removed=0;
        box_probe::tested=box_probe::rejected=box_probe::frames=0;
        sx=x;sy=y;sz=z;
        tourStats={};tourStats.active=true;
    }
    if(age>=16) cannonTick=180+(age-16);
    if(++age<=76)return;
    auto& s=tourStats;
    s.active=false;cannonTick=0;
    run_input::release();
    float fps=s.ns?1e9*s.count/s.ns:0;
    unsigned n=std::max(1u,s.count);
    SDL_Log("tour leg %u %d %s %.0f %.0f %.0f %.0f %.0f %.0f %u %.2f %.2f %.2f %u %u %u %u %u",
        i,int(off),l.name.c_str(),sx,sy,sz,x,y,z,s.count,fps,s.worst*1e-6,s.swap*1e-6/n,
        s.calls/n,s.sprites/n,s.large/n,s.peak,s.slow);
    age=0;
    if(box_probe::ready)SDL_Log("aabb leg %u %u %u %u %u",i,unsigned(soc::enabled),box_probe::frames,box_probe::tested,box_probe::rejected);
    if(soc::ready)SDL_Log("soc leg %u %u %u %u",i,unsigned(soc::enabled),soc::frames,soc::removed);
    if(cube::active)SDL_Log("cube leg %u %u %u %u",i,cube::attempts,cube::hits,cube::removed);
    if(bvh::active)SDL_Log("flat leg %u %u",i,bvh::flatPasses);
    if(bvh::active)SDL_Log("packed leg %u %u %u %u",i,packed_pvs::metrics.passes,packed_pvs::metrics.misses,packed_pvs::metrics.bytes);
    if(bvh::active)SDL_Log("bvh leg %u %u %u %u %u %u",i,bvh::mode,bvh::stats.nodes,bvh::stats.skipped,bvh::stats.packets,bvh::stats.culled);
    if(atlas::active){
        std::string samples;
        for(unsigned j=0;j<std::min(s.count,128u);j++)samples+=" "+std::to_string(s.frameUs[j]);
        SDL_Log("atlas times %u%s",i,samples.c_str());
    }
    if(atlas::active)SDL_Log("atlas leg %u %u %u %u %u %u %u %u",i,unsigned(atlas::enabled),
        unsigned(atlas::checked),atlas::passes,atlas::hits,atlas::directional,bvh::stats.packets,bvh::stats.culled);
    if(!atlas::active && !inventory::traceRoute && !bvh::active && !profileNO && !off && (cube::active || fps<55 || s.slow>=5 || s.peak>50)){off=true;return;}
    off=walk_cache::hideParticles=false;
    ++i;
}
}
