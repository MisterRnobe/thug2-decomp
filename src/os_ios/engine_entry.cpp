#ifdef IPAD_ISOLATE
#include "platform/isolate.h"
#include "boston_run.h"
#include "city_survey.h"
#include "render_mobile/world.h"
#include "render_mobile/mobile_particles.h"
#endif
#ifdef IPAD_RASTER_TEST
#include "render_mobile/gles/raster_test.h"
#endif
#ifdef IPAD_BO_WORLD
#include "render_mobile/boston.h"
#include "render_mobile/mobile_range.h"
#endif
#ifdef IPAD_SECTORS
#include "render_mobile/sectors.h"
#endif
#ifdef IPAD_WORLD_ATLAS
#include "render_mobile/world_atlas.h"
#endif
#include "render_mobile/gles/state_batch.h"
#include "render_mobile/geometry_cpu.h"
#ifdef IPAD_LAYER_CPU_COMPARE
#include "render_mobile/gles/layer_cpu_probe.h"
#endif
#ifdef IPAD_HUD_COMPARE
#include "render_mobile/gles/hud.h"
#endif
#ifdef IPAD_EFFECT_COMPARE
#include <cstdlib>
#include <cstdio>
#include "engine/script/nodes.h"
#include "game/commands/game_cfuncs.h"
#include "render_mobile/mobile_particles.h"
#endif
#ifdef IPAD_WATER_SNAPSHOT
#include "render_mobile/water_snapshot.h"
#endif
#ifdef IPAD_STAGING_TRACE
#include <mach/mach.h>
#endif
#ifdef IPAD_ROUTE_DJ
#include "engine/script/cscript.h"
#include "render_mobile/mobile_particles.h"
#endif
#include "render_mobile/level_fast.h"
#include "render_mobile/gles/mip_probe.h"
#include "render_mobile/gles/discard_probe.h"
#include "render_mobile/gles/particle_probe.h"
#include "render_mobile/compact_skin.h"
#include "platform/ipad_sim.h"
#include "overlay.h"
#include "render_mobile/candidates.h"
#include "render_mobile/object_submission.h"
#include "render_mobile/gles/layer_probe.h"
#include "render_mobile/gles/batch_probe.h"
#ifdef IPAD_STREAM_COMPARE
#include "render_mobile/gles/stream_probe.h"
#endif
#ifdef IPAD_CACHE_COMPARE
#include "render_mobile/gles/state_cache.h"
#endif
#ifdef IPAD_NOOP_COMPARE
#include "render_mobile/gles/noop.h"
#endif
#ifdef IPAD_DIAGNOSTIC_LEVEL
#include "game/front_end/start_level.h"
#include "render_mobile/gles/jump_trace.h"
#ifdef IPAD_CITY_COMPARE
#include "render_mobile/gles/targets.h"
#endif
#include "game/front_end/front_end.h"
#include "platform/process_flags.h"
#include "render_mobile/mobile_particles.h"
#include "game/skate/skate_module.h"
#include "game/rider/rider.h"
#include "game/rider/test_view.h"
#include "engine/gfx/renderer.h"
#include "engine/gfx/render_camera.h"
#include "engine/gfx/screen.h"
#include <cmath>
#endif
#include "render_pc/movie.h"
#include "engine/media/movie.h"
#include "media_ffmpeg/ffmpeg_movie.h"
#include "app/command_table.h"
#include "game/save_cards/memcard.h"
#include "app/startup.h"
#include "engine/gfx/glyphs.h"
#include "engine/gfx/settings.h"
#include "engine/script/patched.h"
#include "render_pc/d3d9_device.h"

#include "engine/gfx/gpu.h"
#include "engine/gfx/gpu_context.h"
#include "engine/gfx/ui_backend.h"
#include <string_view>
#include "engine/file/disk.h"
#include "engine/file/file_sources.h"
#include "engine/file/file_system.h"
#include "engine/file/file_load.h"
#include "engine/net/transport.h"
#include "engine/net/loopback_transport.h"
#include "engine/script/host.h"
#include "engine/script/cscript.h"
#include "engine/script/param_struct.h"
#include "engine/script/qb.h"
#include "base/core/checksums.h"
#include "base/core/str.h"
#include "engine/sys/startup_init.h"
#include "engine/sys/mlp.h"
#include "os_macos/macos_disk.h"
#include "os_macos/sdl_audio.h"
#include "engine/audio/stream_playback.h"

#include "engine/audio/audio_device.h"
#include "engine/audio/music_player.h"
#include "os_macos/macos_transport.h"
#include "script_qb/qb_host.h"
#include "script_qb/ts_bridge.h"
#include "game/commands/node_hooks.h"
#include "game/front_end/pad_hooks.h"
#include "platform/gamespy.h"
#include "game/online/online_hosts.h"
#include "game/online/online_identity.h"
#include "game/online/transport_hooks.h"
#include "game/rider/debug_collision.h"
#include "game/skate/render_hooks.h"
#include "game/skate/sys_hooks.h"
#include "game/world/object_hooks.h"

#include "engine/pad_input/input_setup.h"
#include "engine/pad_input/input_source.h"
#include "engine/pad_input/sdl_input.h"
#include "engine/ext/extension.h"
#include "engine/gfx/engine_parts.h"
#include "platform/debug_log.h"
#include "platform/platform_config.h"
#include "platform/sdl_events.h"
#include "platform/sdl_window.h"
#include "platform/frame_profile.h"
#include "platform/run_log.h"
#include "platform/test_workspace.h"
#include <cstdlib>
#include <SDL3/SDL.h>

namespace sys {
void fast_exit()
{
    audio::stop_stream_thread();
    log_flush();
    std::_Exit(0);
}
} // namespace sys

#include "render_mobile/gles/install.h"

int boot_engine(const char* directory)
{
#ifdef IPAD_DIAGNOSTIC_LEVEL
    constexpr char command[] = "THUG2 -level " IPAD_DIAGNOSTIC_LEVEL " -at " IPAD_DIAGNOSTIC_SPOT;
#ifdef IPAD_FACADES
    if(const char* root=SDL_GetBasePath()){
        std::string city;
        std::ifstream(std::string(root)+"BO.live")>>city;
        if(city=="BO" && std::ifstream(std::string(root)+"BO.hospital"))
            island::walk_cache::hospitalView=0;
        if(city=="BO"){
            using namespace render::mobile_particles;
            std::ifstream config(std::string(root)+"BO.cannon");
            if(config>>cannonMode){
                config>>std::hex>>cannonFilter>>cannonSecond;
                render::mobile::lateWorld=false;
                island::walk_cache::hospitalView=0;
            }
        }
        island::berlinView=city=="BE";
        island::manualView=city=="BO" || island::berlinView;
        if(island::manualView && std::ifstream(std::string(root)+"BO.nodiscard"))
            island::matprobe::selected=island::matprobe::noDiscard;
    }
    if(SDL_GetBasePath() && island::survey::load(SDL_GetBasePath())){
        island::manualView=true;
        island::drive::on=island::survey::city=="BO";
        sys::set_startup_command_line(island::survey::command.c_str());
    }else if(island::manualView){
        island::drive::on=!island::berlinView;
        const char* live=island::berlinView?"THUG2 -level BE -at -2894,137,-1465,-17.85":
                                             "THUG2 -level BO -at 419,10,2330,-154.33";
        if(island::walk_cache::hospitalView>=0)live="THUG2 -level BO -at 2099,14,752,-90";
        sys::set_startup_command_line(live);
        SDL_Log("manual view %s",live);
    }else
#endif
    sys::set_startup_command_line(command);
    ext::add(frontend::begin_level::extension());
    // Record a reusable -at value, including any adjustment from collision or player input.
    struct DiagnosticRun final : ext::Extension {
#if defined(IPAD_EFFECT_COMPARE) && (!defined(IPAD_ROUTE_BO) || defined(IPAD_MIST_COMPARE))
        void place_camera(gfx::ViewCam* camera, int viewport) override
        {
            if (!render::gles::trace::cancelled && (!render::gles::trace::cityEnd || frames < render::gles::trace::cityEnd))
                frontend::test_view::place_camera(camera,viewport);
        }
#endif
#ifdef IPAD_ISOLATE
        island::BostonRun run;
        bool walking{};
#endif
        unsigned frames{};
        bool held{}, moving{};
        void after_menu_frame(modules::FrontEnd* menu, bool owned) override
        {
            auto& cancelled = render::gles::trace::cancelled;
            auto* skate = modules::Skate::sole();
            auto* rider = skate ? skate->get_home_rider() : nullptr;
            if (!render::current_level() || !rider || owned || (menu && menu->is_paused())) {
#ifdef IPAD_ISOLATE
                island::route=false;
#endif
#ifdef IPAD_ISOLATE
                island::run_input::release();
#endif
                if (held || moving) diagnostic_input(false, false);
                held = moving = false;
                if (frames) cancelled = true;
#ifdef IPAD_NOOP_COMPARE
                render::gles::noop::set(false);
#endif
#ifdef IPAD_OVERLAY_COMPARE
                diagnostic_hide_overlay(false);
#endif
                return;
            }
            ++frames;
#ifdef IPAD_ISOLATE
            island::tick=frames;
            island::route=false;
#endif
            render::gles::trace::tick = frames;
            render::gles::trace::riderY = rider->at_point().y;
            if (!diagnostic_control()) cancelled = true;
#ifdef IPAD_ISOLATE
            if(island::manualView){
                cancelled=true;
                namespace wc=island::walk_cache;
                if(!island::survey::legs.empty()){
                    auto p=rider->at_point();
                    island::survey::step(frames,rider,p.x,p.y,p.z);
                    return;
                }
                if(render::mobile_particles::cannonMode>=0){
                    using namespace render::mobile_particles;
                    cannonTick=frames;
                    wc::hideParticles=cannonMode==1;
                    if(frames==180){
                        auto* event=script::spawn_script("BO_Cannon_Event",nullptr);
                        SDL_Log("cannon start mode=%d filter=%08x spawned=%d",cannonMode,cannonFilter,!!event);
                    }
                }
                if(frames==300 && !island::berlinView && std::ifstream(std::string(SDL_GetBasePath())+"BO.cost")){
                    wc::harbor=true;
                    wc::step=0;
                    wc::nearPlane=2;
                    wc::costRequested=island::arch::armed=true;
                } else if(frames==300 && std::ifstream(std::string(SDL_GetBasePath())+"BO.mat")){
                    island::matprobe::requested=true;
                    wc::harbor=!island::berlinView;
                    wc::step=0;wc::nearPlane=2;wc::biasUnits=4;
                    island::arch::armed=true;
                } else if(frames==300 && std::ifstream(std::string(SDL_GetBasePath())+"BO.arch")){
                    wc::harbor=!island::berlinView;
                    wc::step=0;wc::nearPlane=2;wc::biasUnits=4;
                    island::arch::armed=true;
                } else if(frames==300 && std::ifstream(std::string(SDL_GetBasePath())+"BO.audit")){
                    wc::harbor=!island::berlinView;
                    wc::step=0;
                    wc::nearPlane=2;
                    wc::biasUnits=4;
                    wc::auditing=true;
                } else if(frames==300 && std::ifstream(std::string(SDL_GetBasePath())+"BO.probe")){
                    wc::harbor=!island::berlinView;
                    wc::step=0;
                    wc::nearPlane=2;
                    wc::biasUnits=4;
                    wc::detail=bool(std::ifstream(std::string(SDL_GetBasePath())+"BO.detail"));
                    wc::benchmark=true;
                    SDL_Log("probe begin %s",wc::harbor?"BO":"BE");
                }
                if(frames>=330 && island::arch::armed)island::arch::ready=true;
                if(!wc::benchmark && (frames==1 || frames%15==0)){
                    unsigned id=0, lod=1;
                    std::ifstream in(std::string(SDL_GetBasePath())+"BO.live");
                    std::string city;
                    if(in>>city>>id>>lod && id>island::viewCapture && id<=999){
                        island::drive::on=lod && !island::berlinView;
                        ++island::drive::epoch;
                        island::viewCapture=id;
                        unsigned nearPlane=2, move=0;
                        in>>nearPlane>>move;
                        unsigned units=0;
                        if(in>>units && units<=34)wc::biasUnits=units;
                        wc::nearPlane=nearPlane==16?16:2;
                        wc::harbor=!island::berlinView;
                        wc::step=0;
                        if(move)wc::sweep=id;
                        else wc::sweep=0;
                        auto p=rider->at_point();
                        SDL_Log("manual request %u rider %.2f %.2f %.2f",id,p.x,p.y,p.z);
                    }
                }
                if(wc::sweep){
                    island::run_input::owner=static_cast<objects::GameEntity*>(rider);
                    island::run_input::x=wc::moveX;island::run_input::z=wc::moveZ;
                }else island::run_input::release();
                if(frames==1 || frames%300==0){
                    auto p=rider->at_point();
                    SDL_Log("manual ready %u %.2f %.2f %.2f lod=%d",frames,p.x,p.y,p.z,int(island::drive::on));
                    if(island::matprobe::selected==island::matprobe::noDiscard){
                        namespace mp=island::matprobe;
                        SDL_Log("manual noDiscard tick=%u world=%u cutoff=%u",frames,mp::worldCalls,mp::cutoffs);
                        mp::worldCalls=mp::cutoffs=mp::elements=mp::multi=0;
                    }
                }
                return;
            }
            if(frames==1 && island::mode=='J' && SDL_GetBasePath())
                walking=bool(std::ifstream(std::string(SDL_GetBasePath())+"BO.walk"));
            if(walking){
                render::gles::trace::cityEnd=20000;
                if(cancelled){if(!run.done)run.stop("manual");return;}
                auto& p=rider->at_point();
                run.step(frames,static_cast<objects::GameEntity*>(rider),{p.x,p.y,p.z});
                return;
            }
#endif
#ifdef IPAD_NOOP_COMPARE
            if (cancelled) render::gles::noop::set(false);
#endif
#ifdef IPAD_OBJECT_COMPARE
            if (cancelled) render::mobile::optimizeObjects = true;
#endif
#ifdef IPAD_LAYER_COMPARE
            if (cancelled) render::mobile::layer_probe::enabled = false;
#endif
            if (!cancelled) {
#ifdef IPAD_CITY_ROUTE
#ifdef IPAD_ROUTE_DJ
#if !defined(IPAD_FLIP_COMPARE) && !defined(IPAD_MIST_COMPARE)
                // WDJ1 stores the original spray UVs and no atlas selector.
                // Keep earlier diagnostic routes and captures reproducible.
                render::mobile_particles::sprayVariant = 0;
#endif
#ifdef IPAD_MIST_COMPARE
                constexpr unsigned sprayEnd = 100;
#else
                constexpr unsigned sprayEnd = 160;
#endif
                if (frames >= 60 && frames < sprayEnd && frames % 20 == 0) {
                    static constexpr const char* spray[]{"DJ_Spray","DJ_Spray1","DJ_Spray2","DJ_Spray3","DJ_Spray4"};
                    const auto name = spray[(frames-60)/20];
                    SDL_Log("water script %s started=%d",name,!!script::spawn_script(name,nullptr));
                }
#endif
#ifdef IPAD_WATER_SNAPSHOT
                if (render::water_snapshot::replaying()) {
                    render::gles::trace::cityEnd = 3900;
                    return;
                }
#endif
#if defined(IPAD_EFFECT_COMPARE) && (defined(IPAD_ROUTE_BE) || defined(IPAD_ROUTE_BA))
                // Activate the original level nodes once without triggering unrelated missions.
                if (frames == 90) {
                    using namespace render::mobile_particles;
                    auto activate = [](uint32_t id) {
                        auto* node = level_nodes::fetch_vertex(id,false);
                        if (node && !commands::node_is_alive(id)) commands::create_from_node(node);
                        SDL_Log("effect node %08x present=%d",id,node!=nullptr);
                    };
#ifdef IPAD_ROUTE_BA
                    // Four fountain nozzles, the crab smoke and the fire node.
                    for (auto id : {0x4e0f71a2u, 0x35abe707u, 0xaca2b6bdu, 0xdba5862bu, 0x0c1a804eu, 0x58950e47u}) activate(id);
#else
                    activate(smokeNodes[0]);
                    activate(steamNodes[0]);
#endif
                }
#endif
                // Independent launches keep each section reproducible even after a bail.
                struct Leg { const char* name; float x, y, z, heading; };
                static constexpr Leg legs[] = {
#if defined(IPAD_TRIPLE)
                    {"Street",-2526,131,-1278,90}, {"Hospital",2099,14,752,-90},
                    {"Street",-2526,131,-1278,90}, {"Hospital",2099,14,752,-90},
                    {"Street",-2526,131,-1278,90}, {"Hospital",2099,14,752,-90},
#elif defined(IPAD_GURNEY)
                    {"Gurney",3209,47,587,-90},
#elif defined(IPAD_MIST_COMPARE) && defined(IPAD_ROUTE_DJ)
                    {"Warm",1850,-300,4830,0},
                    {"SingleA0",1850,-300,4830,0}, {"SingleA1",1850,-300,4830,0},
                    {"DoubleB1",-415,-880,6050,180}, {"DoubleB0",-415,-880,6050,180},
                    {"DoubleC0",-415,-880,6050,180}, {"DoubleC1",-415,-880,6050,180},
                    {"SingleD1",1850,-300,4830,0}, {"SingleD0",1850,-300,4830,0},
#elif defined(IPAD_MIST_COMPARE) && defined(IPAD_ROUTE_BA)
                    {"Warm",6210,1,9117,90},
                    {"SpoutA0",6210,1,9117,90}, {"SpoutA1",6210,1,9117,90},
                    {"CrabB1",3379,0,2239,0}, {"CrabB0",3379,0,2239,0},
                    {"CrabC0",3379,0,2239,0}, {"CrabC1",3379,0,2239,0},
                    {"SpoutD1",6210,1,9117,90}, {"SpoutD0",6210,1,9117,90},
#elif defined(IPAD_MIST_COMPARE)
                    {"Warm",2099,14,752,-90},
                    {"HospitalA0",2099,14,752,-90}, {"HospitalA1",2099,14,752,-90},
                    {"StreetB1",-2526,131,-1278,90}, {"StreetB0",-2526,131,-1278,90},
                    {"StreetC0",-2526,131,-1278,90}, {"StreetC1",-2526,131,-1278,90},
                    {"HospitalD1",2099,14,752,-90}, {"HospitalD0",2099,14,752,-90},
#elif defined(IPAD_ROUTE_DJ)
                    {"Dam0",-629,-1260,2848,180}, {"Dam6",-629,-1260,2848,180}, {"Dam12",-629,-1260,2848,180},
                    {"Mid6",-740,-1450,2110,180}, {"Mid12",-740,-1450,2110,180}, {"Mid0",-740,-1450,2110,180},
                    {"Low12",-750,-1790,1200,180}, {"Low0",-750,-1790,1200,180}, {"Low6",-750,-1790,1200,180},
                    {"Repeat12",-629,-1260,2848,180}, {"Repeat6",-629,-1260,2848,180}, {"Repeat0",-629,-1260,2848,180},
                    {"Close6",-619,-1260,2830,180}, {"Close0",-619,-1260,2830,180}, {"Close12",-619,-1260,2830,180},
#elif defined(IPAD_EFFECT_COMPARE) && defined(IPAD_ROUTE_BE)
                    {"Warm",2830,65,1910,0},
                    {"SmokeA0",2830,65,1910,0}, {"SmokeA1",2830,65,1910,0},
                    {"SteamB1",2860,65,800,180}, {"SteamB0",2860,65,800,180},
                    {"SteamC0",2860,65,800,180}, {"SteamC1",2860,65,800,180},
                    {"SmokeD1",2830,65,1910,0}, {"SmokeD0",2830,65,1910,0},
                    {"SteamE0",2860,65,800,180}, {"SteamE1",2860,65,800,180},
                    {"SmokeF1",2830,65,1910,0}, {"SmokeF0",2830,65,1910,0},
                    {"SmokeG0",2830,65,1910,0}, {"SmokeG1",2830,65,1910,0},
#elif defined(IPAD_EFFECT_COMPARE) && defined(IPAD_ROUTE_SE)
                    {"Warm",-181,-2157,7686,180},
                    {"AltarA0",-181,-2157,7686,180}, {"AltarA1",-181,-2157,7686,180},
                    {"PitB1",-181,-2157,8580,0}, {"PitB0",-181,-2157,8580,0},
                    {"PitC0",-181,-2157,8580,0}, {"PitC1",-181,-2157,8580,0},
                    {"AltarD1",-181,-2157,7686,180}, {"AltarD0",-181,-2157,7686,180},
#elif defined(IPAD_EFFECT_COMPARE)
                    {"Warm",-1802,3,1118,0},
                    {"FireA0",-1802,3,1118,0}, {"FireA1",-1802,3,1118,0},
                    {"FireD1",-1802,3,1118,0}, {"FireD0",-1802,3,1118,0},
                    {"FireE0",-1802,3,1118,0}, {"FireE1",-1802,3,1118,0},
                    {"FireB1",-1802,3,1118,0}, {"FireB0",-1802,3,1118,0},
                    {"FireF0",-1802,3,1118,0}, {"FireF1",-1802,3,1118,0},
                    {"FireG1",-1802,3,1118,0}, {"FireG0",-1802,3,1118,0},
                    {"FireC0",-1802,3,1118,0}, {"FireC1",-1802,3,1118,0},
#elif defined(IPAD_ROUTE_BO)
                    #include "boston_route.inc"
#elif defined(IPAD_ROUTE_BE)
                    {"Checkpoint",27,125,-1806,-75}, {"Tunnel",2710,60,1043,-90},
                    {"Victory",-2061,120,-2198,5}, {"Alley",1639,120,-2094,0},
                    {"Zoo",-3628,132,-315,0}, {"Patio",-1920,125,-600,90},
                    {"HighScore",-893,-115,-1164,-90}, {"Roof",-3020,832,3240,23},
                    {"Phil",-3328,160,2400,0}, {"Blue",-3036,125,2074,90},
                    {"Red",2442,65,-1768,-23}, {"Yellow",-3660,125,-1805,45},
                    {"Green",1466,65,2102,0}, {"Team",-926,802,175,-90},
                    {"Tagger",1174,95,2537,90},
#else
                    {"Guell", 1992, 12, -1711, 0},
                    {"Bull", 4299, 0, -1200, -90},
                    {"Hospital", 245, 0, -959, 3},
                    {"Spiral", 807, 0, 166, 13},
                    {"Sants", 1821, 0, 2789, 90},
                    {"Bridge", 3636, 0, 2862, 26},
                    {"Waterfront", 6496, 0, 9167, 22},
                    {"Return", 6395, 0, 8824, -154},
                    {"Harbor", 3551, 0, 2433, -95},
                    {"West", 444, 0, 1038, 92},
                    {"East", 3941, 0, 2153, -167},
                    {"Center", 2690, 0, -603, -9},
                    {"Park", 1227, 120, -2558, 16},
                    {"Plaza", 3053, 0, 1899, -165},
                    {"Street", 3423, 0, -1204, -90},
#endif
                };
#ifdef IPAD_ISOLATE
                constexpr unsigned first=300, length=island::length, warm=island::warm, laps=1;
#ifdef IPAD_TRIPLE
                static_assert(std::size(legs)==6);
#else
                static_assert(std::size(legs)==15);
#endif
#elif defined(IPAD_GURNEY)
                // Balanced crossover: every variant occupies each position once.
                // Bit 1 selects Retina, bit 0 enables the usual limited particles.
                static constexpr unsigned order[] = {3,2,0,1, 2,1,3,0, 1,0,2,3, 0,3,1,2};
                constexpr unsigned first = 300, length = 240, warm = 60, laps = std::size(order);
#elif defined(IPAD_MIST_COMPARE) || (defined(IPAD_EFFECT_COMPARE) && defined(IPAD_ROUTE_SE))
                constexpr unsigned first = 300, length = 160, warm = 40, laps = 1;
#elif defined(IPAD_STAGING_TRACE) || defined(IPAD_TEXTURE_TRACE) || defined(IPAD_WORLD_PROFILE)
                constexpr unsigned first = 300, length = 240, warm = 60, laps = 1;
#elif defined(IPAD_SKIN_COMPARE) || defined(IPAD_PARTICLE_COMPARE) || defined(IPAD_DISCARD_COMPARE) || defined(IPAD_MIP_COMPARE) || defined(IPAD_LAYER_COMPARE) || defined(IPAD_SHADER_TRACE) || defined(IPAD_OBJECT_COMPARE) || defined(IPAD_VISIBILITY_COMPARE) || defined(IPAD_SIM_COMPARE) || defined(IPAD_LEVEL_COMPARE) || defined(IPAD_BATCH_COMPARE)
                static_assert(std::size(legs) == 15);
                constexpr unsigned first = 300, length = 240, warm = 60, laps = 2;
#elif defined(IPAD_STREAM_COMPARE)
                constexpr unsigned first = 120, length = 300, warm = 60, laps = 2;
#elif defined(IPAD_GL_STAGES)
                constexpr unsigned first = 120, length = 300, warm = 60;
                constexpr unsigned laps = render::gles::noop::modes;
#else
                constexpr unsigned first = 120, length = 540, warm = 60;
#if defined(IPAD_CACHE_COMPARE) || defined(IPAD_CITY_COMPARE) || defined(IPAD_WAIT_COMPARE) || defined(IPAD_OVERLAY_COMPARE) || defined(IPAD_NOOP_COMPARE)
                constexpr unsigned laps = 2;
#else
                constexpr unsigned laps = 1;
#endif
#endif
#ifdef IPAD_TRIPLE
                static constexpr Leg driveLegs[] = {
                    #include "boston_route.inc"
                };
                const bool driving=island::mode=='J';
                const unsigned sections=driving?2*std::size(driveLegs):std::size(legs);
                const unsigned end=first+sections*length;
                auto routeLeg=[&](unsigned i)->const Leg&{
                    return driving?driveLegs[i/2]:legs[i%std::size(legs)];
                };
#else
                constexpr unsigned end = first + laps * length * std::size(legs);
                auto routeLeg=[&](unsigned i)->const Leg&{return legs[i%std::size(legs)];};
#endif
                render::gles::trace::cityEnd = end;
                const auto& pos = rider->at_point();
                render::gles::trace::riderX = pos.x;
                render::gles::trace::riderZ = pos.z;
                const bool active = frames >= first && frames < end;
                const unsigned phase = active ? (frames - first) % length : 0;
#ifdef IPAD_ISOLATE
                island::route=active;
                if (active) {
                    island::phase=phase;
                    island::leg=(frames-first)/length;
                    island::name=routeLeg(island::leg).name;
                    if(island::mode=='J'){
                        if(frames==first)SDL_Log("drive start errors=%u",island::errors);
                        island::drive::on=1-(((island::leg/2)^island::leg)&1);
                        if(phase==0)++island::drive::epoch;
                        if(phase==warm || phase==length-1)
                            SDL_Log("drive position %u %u %.2f %.2f %.2f",island::leg,phase,pos.x,pos.y,pos.z);
                    }
                }
                if(frames==end){
                    if(island::mode=='J')island::drive::on=true;
                    SDL_Log("isolate done %c %u",island::mode,(end-first)/length);
                }
#endif
#ifdef IPAD_GURNEY
                if (frames == first) SDL_Log("city map %s", IPAD_DIAGNOSTIC_LEVEL);
                if (frames == end) diagnostic_gurney(16, true);
#ifdef IPAD_GURNEY_SHOTS
                if (active && frames < first + 4*length && phase == 30)
                    render::gles::trace::request_capture();
#endif
#endif
#ifdef IPAD_SKIN_COMPARE
                namespace probe = render::mobile::compact_skin;
                if (frames == first) SDL_Log("city map %s", IPAD_DIAGNOSTIC_LEVEL);
                probe::verify = active && phase < warm;
                if (active && phase == warm) {
                    probe::counts.vertices = probe::counts.single = probe::counts.compact = 0;
                    probe::counts.nanos = 0;
                }
                if (frames > first && frames <= end && !phase) {
                    const auto& c = probe::counts;
                    SDL_Log("skin_probe vertices=%u single=%u compact=%u checked=%u errors=%u ms=%.4f",
                            c.vertices, c.single, c.compact, c.checked, c.errors, c.nanos * 1e-6);
                }
                if (!active) probe::enabled = false;
                if (active && phase == 25 && (frames-first)/length % std::size(legs) == 0)
                    render::gles::trace::request_capture();
#elif defined(IPAD_PARTICLE_COMPARE)
                namespace probe = render::gles::particle_probe;
                if (frames == first) SDL_Log("particle_scale %u", render::mobile_particles::divisor());
                if (frames == first) SDL_Log("city map %s", IPAD_DIAGNOSTIC_LEVEL);
                if (active && phase == warm) probe::counts = {};
                if (frames > first && frames <= end && !phase) {
                    const auto& c = probe::counts;
                    SDL_Log("particle_probe full=%u reduced=%u specialized=%u errors=%u",
                            c.full, c.reduced, c.specialized, c.errors);
                }
                if (!active) probe::enabled = false;
                if (active && phase == 25 && (frames-first)/length % std::size(legs) == 0)
                    render::gles::trace::request_capture();
#elif defined(IPAD_DISCARD_COMPARE)
                namespace discard = render::mobile::discard_probe;
                if (frames == first) SDL_Log("city map %s", IPAD_DIAGNOSTIC_LEVEL);
                if (active && phase == warm) discard::counts = {};
                if (frames > first && frames <= end && !phase) {
                    const auto& c = discard::counts;
                    SDL_Log("discard draws=%u tested=%u skipped=%u errors=%u",
                            c.draws, c.tested, c.skipped, c.errors);
                }
                if (!active) discard::enabled = false;
                if (active && phase == 25 && (frames-first)/length % std::size(legs) == 0)
                    render::gles::trace::request_capture();
#elif defined(IPAD_MIP_COMPARE)
                namespace mip = render::gles::mip_probe;
                if (frames == first) SDL_Log("city map %s", IPAD_DIAGNOSTIC_LEVEL);
                if (active && phase == warm) mip::filtered = 0;
                if (frames > first && frames <= end && !phase)
                    SDL_Log("mip images=%u bytes=%u filtered=%u errors=%u",
                            mip::images, mip::bytes, mip::filtered, mip::errors);
                if (!active) mip::enabled = false;
                if (active && phase == 25 && (frames-first)/length % std::size(legs) == 0)
                    render::gles::trace::request_capture();
#elif defined(IPAD_TEXTURE_TRACE)
                if (frames == first) {
                    SDL_Log("city map %s", IPAD_DIAGNOSTIC_LEVEL);
                    SDL_Log("texture mode %s", IPAD_TEXTURE_TRACE);
                }
#elif defined(IPAD_LEVEL_COMPARE)
                render::mobile::verifyRange = active && phase < warm;
                if (frames == first) SDL_Log("city map %s", IPAD_DIAGNOSTIC_LEVEL);
                if (frames == end) SDL_Log("range checks=%u errors=%u", render::mobile::rangeChecks, render::mobile::rangeErrors);
#elif defined(IPAD_SIM_COMPARE)
                if (frames == first) SDL_Log("city map %s", IPAD_DIAGNOSTIC_LEVEL);
#elif defined(IPAD_VISIBILITY_COMPARE)
                if (frames == first) SDL_Log("city map %s", IPAD_DIAGNOSTIC_LEVEL);
                render::mobile::verifyVisibility = active && phase < warm;
                if (frames == end)
                    SDL_Log("visibility checks=%u errors=%u", render::mobile::visibilityChecks, render::mobile::visibilityErrors);
#elif defined(IPAD_OBJECT_COMPARE)
                if (frames == first) SDL_Log("city map %s", IPAD_DIAGNOSTIC_LEVEL);
                if (!active) render::mobile::optimizeObjects = true;
#elif defined(IPAD_SHADER_TRACE) || defined(IPAD_WORLD_PROFILE)
                if (frames == first) SDL_Log("city map %s", IPAD_DIAGNOSTIC_LEVEL);
#ifdef IPAD_WORLD_PROFILE
#ifdef IPAD_EFFECT_COMPARE
                {
                    using namespace render::mobile_particles;
                    const unsigned legIndex = active ? (frames-first)/length : 0;
#if defined(IPAD_ROUTE_BO) && !defined(IPAD_MIST_COMPARE)
                    constexpr unsigned captures = 2;
#else
                    constexpr unsigned captures = 4;
#endif
                    if (phase == 24 && legIndex && legIndex <= captures) {
                        captureIndex = (legIndex>2 ? 2 : 0) + unsigned(legIndex==2 || legIndex==3);
                        render::gles::trace::request_capture();
                    }
#ifdef IPAD_MIST_COMPARE
#ifdef IPAD_RASTER_TEST
                    auto& rc=render::raster_test::counts;
                    if (active && phase==warm) rc={};
                    if (frames>first && frames<=end && phase==0) {
                        if (render::raster_test::test>=10) {
                            SDL_Log("reuse %u %u %u %u %u %u %u %u %u",(frames-first)/length-1,
                                    rc.requests,rc.one,rc.two,rc.four,rc.eight,rc.hits,rc.samplers,rc.units);
                        }
                        SDL_Log("raster binds %u %u %u %u %u",(frames-first)/length-1,
                                rc.binds,rc.worldBinds,rc.created,rc.failures);
                        SDL_Log("raster sample %u %u %u %u %u %u",(frames-first)/length-1,
                                rc.draws,rc.elements,rc.layered,rc.multi,rc.changed);
                    }
#elif defined(IPAD_BO_WORLD)
                    auto& bc=render::mobile::boston::counts;
                    if (active && phase==warm) bc={};
                    if(frames>first && frames<=end && phase==0)
                        SDL_Log("Boston sample %u %u %u %u %u %u",(frames-first)/length-1,
                                bc.frames,bc.meshes,bc.triangles,bc.layered,bc.batches);
#elif defined(IPAD_SECTORS)
                    auto& sc=render::mobile::sectors::counts;
                    if (active && phase==warm) sc={};
                    if (frames>first && frames<=end && phase==0)
                        SDL_Log("sectors sample %u %u %u %u %u %u %u",(frames-first)/length-1,
                                sc.groups,sc.saved,sc.extra,sc.draws,sc.faces,sc.rejected);
#elif defined(IPAD_WORLD_ATLAS)
                    auto& wa = render::mobile::world_atlas::counts;
                    if (active && phase==warm) wa={};
                    if (frames>first && frames<=end && phase==0)
                        SDL_Log("worldatlas sample %u %u %u %u %u %u",(frames-first)/length-1,
                                wa.candidates,wa.mapped,wa.draws,wa.packedDraws,wa.binds);
#elif defined(IPAD_STATE_BATCH_COMPARE)
                    auto& sb = render::state_batch::counts;
                    if (active && phase==warm) sb={};
                    if (frames>first && frames<=end && phase==0)
                        SDL_Log("statebatch sample %u %u %u %u %u %u",(frames-first)/length-1,
                                sb.units,sb.textures,sb.draws,sb.bridges,sb.gathered);
#elif defined(IPAD_GEOMETRY_CPU_COMPARE)
                    auto& gc = render::mobile::geometry_cpu::counts;
                    if (active && phase==warm) gc={};
                    if (frames>first && frames<=end && phase==0)
                        SDL_Log("geomcpu sample %u %u %u %u %u %u %u",(frames-first)/length-1,
                                gc.submitted,gc.bypassed,gc.batches,gc.direct,gc.indices,gc.borrowed);
#elif defined(IPAD_LAYER_CPU_COMPARE)
                    auto& lc = render::gles::layer_cpu::counts;
                    if (active && phase==warm) lc={};
                    if (frames>first && frames<=end && phase==0)
                        SDL_Log("layercpu sample %u %u %u %u %u %u",(frames-first)/length-1,
                                lc.invalidations,lc.skipped,lc.draws,lc.sameLayout,lc.bytes);
#elif defined(IPAD_HUD_COMPARE)
                    auto& hud=render::gles::hud_probe::counts;
                    if (active && phase==warm) hud={};
                    if (frames>first && frames<=end && phase==0)
                        SDL_Log("hud sample %u %u %u %u %u %u %u",(frames-first)/length-1,
                                hud.generic,hud.textured,hud.masked,hud.solid,hud.controls,hud.fastControls);
#endif
                    if (active && phase==warm) expired=skipped=0;
                    if (measureAggregate && frames>first && frames<=end && phase==0)
                        SDL_Log("spread sample %u %u %u",(frames-first)/length-1,expired,skipped);
#endif
                    if (active && phase == warm) effectQuads={};
                    if (frames>first && frames<=end && phase==0)
                        SDL_Log("effect sample %u %u %u %u",(frames-first)/length-1,
                                effectQuads[0],effectQuads[1],effectQuads[2]);
                }
#elif defined(IPAD_WATER_SHOTS)
                if (active && frames < first + 3*length && phase == 108)
                    render::gles::trace::request_capture();
#else
                if (frames == first + 25) render::gles::trace::request_capture();
#endif
#endif
#elif defined(IPAD_LAYER_COMPARE)
                namespace probe = render::mobile::layer_probe;
                if (frames == first) SDL_Log("city map %s", IPAD_DIAGNOSTIC_LEVEL);
                if (active && phase == warm) probe::counts = {};
                if (frames > first && frames <= end && !phase) {
                    const auto& c = probe::counts;
                    SDL_Log("gllayers frames=%u draws=%u continued=%u programs=%u textures=%u units=%u attributes=%u pointers=%u errors=%u",
                            c.frames, c.draws, c.continued, c.programs, c.textures, c.units, c.attributes, c.pointers, c.errors);
                }
                if (!active) probe::enabled = false;
                if (active && phase == 35 && (frames-first)/length % std::size(legs) == 0)
                    render::gles::trace::request_capture();
#elif defined(IPAD_BATCH_COMPARE)
                namespace probe = render::mobile::batch_probe;
#ifdef IPAD_STATIC_COMPARE
#ifdef IPAD_RESIDENT_COMPARE
                if (frames == first) SDL_Log("resident uploaded=%u errors=%u", probe::uploaded, probe::uploadErrors);
#endif
                if (frames == first) SDL_Log("static strips=%u storage=%u", probe::built, probe::storage);
#endif
                if (frames == first) SDL_Log("city map %s", IPAD_DIAGNOSTIC_LEVEL);
                if (active && phase == warm) probe::counts = {};
                if (frames > first && frames <= end && !phase) {
                    const auto& c = probe::counts;
#ifdef IPAD_RESIDENT_COMPARE
                    SDL_Log("glresident gpu=%u client=%u missed=%u", c.gpu, c.client, c.missed);
#endif
                    SDL_Log("glbatch frames=%u strips=%u merged=%u layered=%u bytes=%u errors=%u",
                            c.frames, c.strips, c.merged, c.layered, c.bytes, c.errors);
                }
                if (!active) probe::enabled = false;
                if (active && phase == 25 && (frames-first)/length % std::size(legs) == 0)
                    render::gles::trace::request_capture();
#elif defined(IPAD_STREAM_COMPARE)
                namespace probe = render::mobile::stream_probe;
                if (active && phase == warm) probe::counts = {};
                if (frames > first && frames <= end && !phase) {
                    const auto& c = probe::counts;
                    SDL_Log("glstream frames=%u objects=%u compatible=%u uploads=%u bytes=%u upload_ms=%.3f errors=%u",
                            c.frames, c.objects, c.compatible, c.uploads, c.bytes, c.uploadNs*1e-6, c.errors);
                }
                if (!active) probe::enabled = false;
                if (active && phase == 25 && (frames-first)/length % std::size(legs) == 0)
                    render::gles::trace::request_capture();
#elif defined(IPAD_CACHE_COMPARE)
                if (active && phase == warm) render::glstate::counts = {};
                if (frames > first && frames <= end && !phase) {
                    const auto& c = render::glstate::counts;
                    SDL_Log("glcache frames=%u requests=%u saved=%u viewport=%u layers=%u",
                            c.frames, c.requests, c.saved, c.viewport, c.layers);
                }
                if (active && phase == 25 && (frames-first)/length % std::size(legs) == 0)
                    render::gles::trace::request_capture();
#elif defined(IPAD_GL_STAGES)
                const auto testMode = active ? render::gles::noop::select((frames-first)/length, std::size(legs))
                                             : render::gles::noop::Mode::warm;
                render::gles::noop::change(phase >= warm/2 ? testMode : render::gles::noop::Mode::warm);
#elif defined(IPAD_NOOP_COMPARE)
                // Each cut gets half a second on the real device for cold resources.
                render::gles::noop::set(active && phase >= warm/2 && ((frames-first)/length)%2);
#elif defined(IPAD_OVERLAY_GL)
                if (frames == first + length + 25) render::gles::trace::request_capture();
#elif !defined(IPAD_GURNEY) && !defined(IPAD_OVERLAY_COMPARE) && !defined(IPAD_WAIT_TRACE) && !defined(IPAD_CITY_COMPARE)
                if (frames == first + 25) render::gles::trace::request_capture();
#endif
                if (active && !phase) {
                    const unsigned index = (frames - first) / length;
                    const auto& leg = routeLeg(index);
#ifdef IPAD_GURNEY
                    const unsigned variant = order[index];
#if defined(IPAD_GURNEY_COST)
                    diagnostic_gurney(16, true);
                    render::mobile_particles::requested = render::mobile_particles::Mode::quarter;
                    render::mobile_particles::costPass = static_cast<render::mobile_particles::CostPass>(variant);
                    SDL_Log("gurney cost %u %u", index, variant);
#elif defined(IPAD_GURNEY_LAYERS)
                    diagnostic_gurney(16, variant != 0);
                    using render::mobile_particles::Mode;
                    constexpr Mode modes[] = {Mode::off, Mode::quarter, Mode::half, Mode::limited};
                    render::mobile_particles::requested = modes[variant];
#else
                    diagnostic_gurney((variant & 2) ? 16 : 8, variant & 1);
#endif
                    SDL_Log("gurney run %u %u", index, variant);
#endif
#ifdef IPAD_SKIN_COMPARE
                    probe::counts = {};
                    probe::enabled = (index % 2) != IPAD_SKIN_REVERSE;
                    SDL_Log("city variant %s", probe::enabled ? "skin" : "baseline");
#elif defined(IPAD_PARTICLE_COMPARE)
                    probe::enabled = (index % 2) != IPAD_PARTICLE_REVERSE;
                    SDL_Log("city variant %s", probe::enabled ? "particle" : "baseline");
#elif defined(IPAD_DISCARD_COMPARE)
                    discard::enabled = (index % 2) != IPAD_DISCARD_REVERSE;
                    SDL_Log("city variant %s", discard::enabled ? "discard" : "baseline");
#elif defined(IPAD_MIP_COMPARE)
                    mip::enabled = (index % 2) != IPAD_MIP_REVERSE;
                    SDL_Log("city variant %s", mip::enabled ? "mip" : "baseline");
#elif defined(IPAD_LEVEL_COMPARE)
                    render::mobile::fastLevel = index % 2;
                    SDL_Log("city variant %s", render::mobile::fastLevel ? "optimized" : "baseline");
#elif defined(IPAD_SIM_COMPARE)
                    ipad_sim::enabled = index % 2;
                    SDL_Log("city variant %s", ipad_sim::enabled ? "optimized" : "baseline");
#elif defined(IPAD_VISIBILITY_COMPARE)
                    render::mobile::sparseVisibility = index % 2;
                    SDL_Log("city variant %s", render::mobile::sparseVisibility ? "optimized" : "baseline");
#elif defined(IPAD_OBJECT_COMPARE)
                    render::mobile::optimizeObjects = index % 2;
                    SDL_Log("city variant %s", render::mobile::optimizeObjects ? "optimized" : "baseline");
#elif defined(IPAD_SHADER_TRACE)
                    SDL_Log("city variant %s", index < std::size(legs) ? "baseline" : "revisit");
#elif defined(IPAD_LAYER_COMPARE)
                    probe::enabled = index % 2;
                    SDL_Log("city variant %s", probe::enabled ? "layers" : "baseline");
#elif defined(IPAD_BATCH_COMPARE)
#ifdef IPAD_COMBINED_REVERSE
                    probe::enabled = (index % 2) != IPAD_COMBINED_REVERSE;
                    probe::resident = probe::enabled;
                    SDL_Log("city variant %s", probe::enabled ? "combined" : "baseline");
#elif defined(IPAD_RESIDENT_COMPARE)
                    probe::enabled = true;
                    probe::resident = index % 2;
                    SDL_Log("city variant %s", probe::resident ? "resident" : "baseline");
#else
                    probe::enabled = index % 2;
                    SDL_Log("city variant %s", probe::enabled ? "batch" : "baseline");
#endif
#elif defined(IPAD_STREAM_COMPARE)
                    probe::enabled = index % 2;
                    SDL_Log("city variant %s", probe::enabled ? "stream" : "baseline");
#elif defined(IPAD_CACHE_COMPARE)
                    render::glstate::reset();
                    render::glstate::enabled = index % 2;
                    SDL_Log("city variant %s", render::glstate::enabled ? "cached" : "baseline");
#elif defined(IPAD_GL_STAGES)
                    SDL_Log("city variant %s", render::gles::noop::names[unsigned(testMode)]);
#elif defined(IPAD_NOOP_COMPARE)
                    SDL_Log("city variant %s", index % 2 ? "noop" : "baseline");
#elif defined(IPAD_OVERLAY_COMPARE)
                    const bool hide = index % 2 != 0;
                    diagnostic_hide_overlay(hide);
#ifdef IPAD_OVERLAY_GL
                    SDL_Log("city variant %s", hide ? "gles" : "baseline");
#else
                    SDL_Log("city variant %s", hide ? "hidden" : "baseline");
#endif
#elif defined(IPAD_WAIT_COMPARE)
                    render::gles::trace::sampleWaits = index % 2 != 0;
                    SDL_Log("city variant %s", render::gles::trace::sampleWaits ? "sampling" : "baseline");
#elif defined(IPAD_CITY_COMPARE)
                    // An odd number of legs reverses the assignment on lap two.
                    render::gles::optimizeSubmission = index % 2 != 0;
                    SDL_Log("city variant %s", render::gles::optimizeSubmission ? "optimized" : "baseline");
#endif
#if defined(IPAD_ROUTE_DJ) && !defined(IPAD_MIST_COMPARE)
                    static constexpr unsigned density[]{0,6,12,6,12,0,12,0,6,12,6,0,6,0,12};
#ifdef IPAD_FLIP_COMPARE
                    render::mobile_particles::waterDivisor = 0;
                    render::mobile_particles::sprayVariant = density[index];
                    SDL_Log("water flip %u %u",index,density[index]);
#elif defined(IPAD_WATER_LAYERS)
                    using namespace render::mobile_particles;
                    waterDivisor = 0;
                    waterPass = density[index] == 6 ? WaterPass::ribbons :
                                density[index] == 12 ? WaterPass::mobile : WaterPass::normal;
                    SDL_Log("water mobile %u %u %u", index, density[index], unsigned(waterPass));
#else
                    render::mobile_particles::waterDivisor = density[index];
                    SDL_Log("water density %u %u",index,density[index]);
#endif
#endif
#ifdef IPAD_MIST_COMPARE
                    using namespace render::mobile_particles;
                    const bool variant = index==0 || index%4==2 || index%4==3;
#if defined(IPAD_BO_WORLD) || defined(IPAD_RASTER_TEST) || defined(IPAD_SECTORS) || defined(IPAD_WORLD_ATLAS) || defined(IPAD_STATE_BATCH_COMPARE) || defined(IPAD_GEOMETRY_CPU_COMPARE) || defined(IPAD_LAYER_CPU_COMPARE) || defined(IPAD_HUD_COMPARE)
#ifdef IPAD_RASTER_TEST
                    static const unsigned probe=[]() -> unsigned {
                        auto* tmp=std::getenv("TMPDIR");
                        if (!tmp) return 0;
                        auto* file=std::fopen((std::string(tmp)+"/thug2-vent-test").c_str(),"r");
                        if (!file) return 0;
                        int mode=0;
                        if (std::fscanf(file,"%d",&mode)!=1) mode=0;
                        std::fclose(file);
                        return mode>=1 && mode<=12 ? mode : 0;
                    }();
                    render::raster_test::test=probe;
                    render::raster_test::variant=variant;
                    if (!index) SDL_Log("raster mode %u",probe);
#elif defined(IPAD_BO_WORLD)
                    namespace bo=render::mobile::boston;
                    if(!index){
                        unsigned dist=15, range=60, lod=0;
                        if(auto* f=std::fopen("/Applications/THUG2.app/BO.cfg","r")){
                            if(std::fscanf(f,"%u %u",&dist,&range)!=2 || dist>100 || range>120){dist=15;range=60;}
                            else if(std::fscanf(f,"%u",&lod)!=1)lod=0;
                            std::fclose(f);
                        }
                        render::mobile::boston::metres=dist;
                        render::mobile_range::requested=range;
                        bo::compareLod=lod==1;
                        SDL_Log("Boston config %u %u %u",dist,range,unsigned(bo::compareLod));
                    }
                    bo::enabled=bo::compareLod || variant;
                    bo::reduced=bo::compareLod && variant;
#elif defined(IPAD_SECTORS)
                    if (!index) SDL_Log("sectors metres %u",unsigned(IPAD_SECTOR_METRES));
                    render::mobile::sectors::enabled=variant;
#elif defined(IPAD_WORLD_ATLAS)
                    render::mobile::world_atlas::enabled=variant;
#elif defined(IPAD_STATE_BATCH_COMPARE)
                    if (!index) SDL_Log("statebatch mode %s", IPAD_STATE_BATCH_MODE);
                    render::state_batch::enabled=variant;
#elif defined(IPAD_GEOMETRY_CPU_COMPARE)
                    render::mobile::geometry_cpu::enabled=variant;
#elif defined(IPAD_LAYER_CPU_COMPARE)
                    render::gles::layer_cpu::enabled=variant;
#else
                    render::gles::hud_probe::enabled=variant;
#endif
                    ventTest=VentTest::allShaders;
                    simplifyMist=true;
#elif defined(IPAD_ROUTE_BA)
                    comparePlumes=true;
                    enablePlumes=variant;
                    ventTest=VentTest::allShaders;
#else
                    static const int test = [] {
                        const char* tmp=std::getenv("TMPDIR");
                        if (!tmp) return 0;
                        const auto file=std::string(tmp)+"/thug2-vent-test";
                        auto* in=std::fopen(file.c_str(),"r");
                        if (!in) return 0;
                        int mode=std::fgetc(in)-'0';
                        std::fclose(in);
                        return mode>=1 && mode<=9 ? mode : 0;
                    }();
                    measureAggregate = test==9;
                    skipSpread = !measureAggregate || variant;
                    ventTest = measureAggregate ? VentTest::allShaders :
                               variant ? VentTest(test) : VentTest::normal;
                    simplifyMist = test || variant;
                    if (test) SDL_Log("vent test %d",test);
#endif
                    SDL_Log("effect pass %u %u",index,unsigned(variant));
#elif defined(IPAD_EFFECT_COMPARE)
                    render::mobile_particles::mergeEffects = index==0 || index%4==2 || index%4==3;
                    SDL_Log("effect pass %u %u",index,unsigned(render::mobile_particles::mergeEffects));
#endif
#if defined(IPAD_EFFECT_COMPARE) && (!defined(IPAD_ROUTE_BO) || defined(IPAD_MIST_COMPARE))
                    using frontend::test_view::CameraHold;
#if defined(IPAD_MIST_COMPARE) && defined(IPAD_ROUTE_DJ)
                    const CameraHold shot = leg.name[0]=='D'
                        ? CameraHold{{-375,-865,6120},{-66,-124,-348}}
                        : CameraHold{{1880,-252,4730},{35,-136,300}};
#elif defined(IPAD_MIST_COMPARE) && defined(IPAD_ROUTE_BA)
                    const CameraHold shot = leg.name[0]=='C'
                        ? CameraHold{{3506,128,2554},{0,-22,200}}
                        : CameraHold{{6367,90,8860},{0,10,257}};
#elif defined(IPAD_MIST_COMPARE)
                    const CameraHold shot = leg.name[0]=='S'
                        ? CameraHold{{-2530,211,-1278},{204,-30,0}}
                        : CameraHold{{2160,94,604},{-165,-22,0}};
#elif defined(IPAD_ROUTE_BE)
                    const CameraHold shot = leg.name[0]=='W' || leg.name[1]=='m'
                        ? CameraHold{{2730,240,2780},{50,-90,-390}}
                        : CameraHold{{2850,210,706},{0,185,-450}};
#else
                    const CameraHold shot = leg.name[0]=='P'
                        ? CameraHold{{-181,-2300,9040},{0,-210,420}}
                        : CameraHold{{-181,-1910,7600},{0,20,-700}};
#endif
                    (void)frontend::test_view::lock_camera(shot);
#endif
#if !defined(IPAD_EFFECT_COMPARE) || !defined(IPAD_ROUTE_SE)
                    frontend::test_view::Vec3 actual{};
#ifdef IPAD_MIST_COMPARE
                    constexpr bool onBoard = false;
#else
                    constexpr bool onBoard = true;
#endif
                    const auto error = frontend::test_view::jump_to({leg.x, leg.y, leg.z}, true, leg.heading, &actual, onBoard);
                    if (!error.empty()) {
                        SDL_Log("diagnostic: %s", error.c_str());
                        cancelled = true;
                    }
#endif
#ifdef IPAD_STAGING_TRACE
                    task_vm_info_data_t vm{};
                    mach_msg_type_number_t words = TASK_VM_INFO_COUNT;
                    if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&vm), &words) == KERN_SUCCESS &&
                        words >= TASK_VM_INFO_REV1_COUNT)
                        SDL_Log("stage_memory leg=%s footprint=%llu resident=%llu", leg.name,
                                (unsigned long long)vm.phys_footprint, (unsigned long long)vm.resident_size);
#endif
                    SDL_Log("city leg %s %u %u %u", leg.name, frames + warm, frames + length, end);
                }
#ifdef IPAD_CITY_COMPARE
                if (!active || cancelled) render::gles::optimizeSubmission = true;
#endif
#ifdef IPAD_EFFECT_COMPARE
                // Coast past the barrel without scripted acceleration or jumps.
                constexpr bool go = false;
#else
                const bool go = active && !cancelled && phase >= 10;
#endif
                const bool press = go && phase >= 120 && (phase - 120) % 180 < 12;
#else
                // Three stationary jumps, then run and skate the same street. Return control at the fountain.
                if (frames == 370 || frames == 670 || frames == 970) {
                    frontend::begin_level::Spot start{};
                    frontend::begin_level::parse_spot(IPAD_DIAGNOSTIC_SPOT, &start);
                    frontend::test_view::Vec3 actual{};
                    const auto error = frontend::test_view::jump_to({start.x, start.y, start.z}, true,
                        frames == 970 ? start.heading : start.heading + 180.f, &actual, frames == 670);
                    if (!error.empty()) {
                        SDL_Log("diagnostic: %s", error.c_str());
                        cancelled = true;
                    }
                }
                const bool go = !cancelled && ((frames >= 390 && frames < 650) || (frames >= 690 && frames < 950));
                const bool press = (frames >= 120 && frames < 360 && (frames - 120) % 90 < 8) ||
                                   (go && frames % 150 >= 30 && frames % 150 < 40);
#endif
                if (press != held || go != moving) {
                    diagnostic_input(go, press);
                    held = press;
                    moving = go;
                }
            }
#ifdef IPAD_OVERLAY_COMPARE
            if (cancelled || (render::gles::trace::cityEnd && frames >= render::gles::trace::cityEnd))
                diagnostic_hide_overlay(false);
#endif
            if (frames % 60 == 0) {
                const auto& p = rider->at_point();
                const auto& facing = rider->basis_frame().row[2];
                const auto& camera = render::renderer().render_camera().position;
                SDL_Log("diagnostic: -at %.1f,%.1f,%.1f,%.1f camera %.1f,%.1f,%.1f", p.x, p.y, p.z,
                        std::atan2(facing.x, facing.z) * 57.2957795, camera[0], camera[1], camera[2]);
            }
        }
    };
    static DiagnosticRun run;
    ext::add(run);
#if !defined(IPAD_CITY_ROUTE) || defined(IPAD_PARTICLE_REDUCED)
    using namespace render::mobile_particles;
    requested = mode = diagnosticMode;
#endif
#ifdef IPAD_FACADES
    if(!island::manualView)
#endif
    SDL_Log("diagnostic: %s", command);
#endif
    build_info::prepare_all();

    debug_log::configure(false);
#ifdef IPAD_TRIPLE
    char* save_directory = nullptr; // Isolated render test has no save card.
#else
    char* save_directory = SDL_GetPrefPath(nullptr, "thug2-decomp");
#endif
    if (!save_directory) {
        get_log("save directory unavailable: %s", SDL_GetError());
    }
    save_cards::set_save_directory(save_directory);
    SDL_free(save_directory);
    fs::install_disk(fs::macos::disk());
    file::set_data_directory(directory);
    fs::file_system().add(file::overlay_source());
    fs::file_system().add(file::archive_source());
    fs::file_system().add(file::data_folder_source());
    if (build_info::fetch_flag("debug", "net_loopback", false)) {
        net::install_transport(net::loopback_transport(net::macos::local_names()));
        get_log("net: in-process loopback");
    } else {
        net::install_transport(net::macos::transport());
        get_log("net: iOS IPv4 UDP transport");
    }
    script::keep_qb_names(true);
    script::install_host(script::qb::host());
    script::qb::ts::install();
    app::install_command_tables();
    online::install_transport_hooks();
    commands::install_node_hooks();
    objects::install_game_hooks();
    render::install_game_hooks();
    sio::install_game_hooks();
    sys::install_game_hooks();

    media::install_movie(media::ffmpeg::movie());
    audio::install_device(audio::macos::sdl_device());
    render::install_device(render::d3d9::device());

    sys::run_startup_initialisers();
    os_layer::init_events();
    auto* window = sys::create_sdl_window(sys::WindowApi::kOpenGLES);
    if (!window || !render::gles::install(window, {record_presented_frame, requested_scene_eighths, control_overlay})) {
        SDL_Log("GLES startup failed: %s", SDL_GetError());
        return 1;
    }
    audio::set_sound_device(audio::device().open(window));
    script::init_script_patches();
    render::load_glyph_settings();
    render::load_graphics_settings();
    input::add_source(sio::sdl_source());
    os_layer::init_input(true);
    install_touch(window);
    render::skip_intro_movies() = true;
    char name[] = "THUG2";
    char* arguments[] = {name, nullptr};
    return sys::game_main(1, arguments);
}
