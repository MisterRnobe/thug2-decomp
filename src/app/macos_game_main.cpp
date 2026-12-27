#include "app/command_table.h"
#include "game/save_cards/memcard.h"
#include "app/startup.h"
#include "engine/gfx/glyphs.h"
#include "engine/gfx/settings.h"
#include "engine/script/patched.h"
#include "render_pc/d3d9_device.h"
#include "gpu_metal/gpu_metal.h"
#include "engine/gfx/gpu.h"
#include "engine/gfx/gpu_context.h"
#include "engine/gfx/ui_backend.h"
#include <string_view>
#ifdef THUG2_VULKAN
#include "gpu_vulkan/gpu_vulkan.h"
#endif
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
#include "engine/script/trace_hooks.h"
#include "base/core/checksums.h"
#include "base/core/str.h"
#include "engine/sys/startup_init.h"
#include "engine/sys/mlp.h"
#include "os_macos/macos_disk.h"
#include "os_macos/sdl_audio.h"
#include "engine/audio/stream_playback.h"
#include "media_ffmpeg/ffmpeg_movie.h"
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

namespace {

// The stock front end runs most of its startup between two simulation frames.
void trace_menu_startup(const script::Script* running, script::trace_hooks::CommandKind, uint32_t name,
                        uint32_t, script::Struct* args)
{
    if (script::qb::ts::frame_clock() >= 300) {
        script::trace_hooks::hooks().command = nullptr;
        return;
    }
    if (!running) {
        return;
    }
    const char* caller = script::kept_qb_name(running->script_title());
    const char* command = script::kept_qb_name(name);
    if (!caller || !command) {
        return;
    }
    if (text::compare_caseless(caller, "load_level") == 0) {
        if (text::compare_caseless(command, "LoadQB") == 0) {
            const char* file = nullptr;
            if (args && args->fetch_text(0U, &file, 0) && file) {
                get_log("menu startup: LoadQB %s", file);
            }
        }
        if (text::compare_caseless(command, "mainmenu_startup") == 0) {
            get_log("menu startup: %s calls %s (defined %d)", caller, command, script::find_symbol(name) != nullptr);
        }
    }
    for (const char* stage : {"mainmenu_startup", "maybe_auto_load_from_memory_card", "CheckForCardOnBootup", "auto_load", "back_to_main_menu2",
                              "launch_main_menu", "create_main_menu"}) {
        if (text::compare_caseless(caller, stage) == 0) {
            get_log("menu startup: %s calls %s", caller, command);
            break;
        }
    }

}

} // namespace

namespace {
void close_audio()
{
    audio::stop_stream_thread();
    audio::device().close(audio::get_sound_device());
    audio::set_sound_device(nullptr);
}
}
namespace sys {
void fast_exit()
{
    close_audio();
    frame_profile::flush();
    log_flush();
    SDL_Quit();
    std::_Exit(platform::batch_exit_code());
}
} // namespace sys

#include <unistd.h>

int main(int argc, char** argv)
{
    // Finder launches bundles with a different working directory.
    if (access("./out/macos-game-data/Data", R_OK) != 0 && chdir(THUG2_PROJECT_DIR) != 0) {
        SDL_Log("Could not locate THUG2 project directory");
        return 1;
    }
    build_info::prepare_all();
    log_open();
    debug_log::configure(false);
    char* save_directory = SDL_GetPrefPath(nullptr, "thug2-decomp");
    if (!save_directory) {
        get_log("save directory unavailable: %s", SDL_GetError());
    }
    save_cards::set_save_directory(save_directory);
    SDL_free(save_directory);
    fs::install_disk(fs::macos::disk());
    file::set_data_directory("./out/macos-game-data/Data/");
    fs::file_system().add(file::overlay_source());
    fs::file_system().add(file::archive_source());
    fs::file_system().add(file::data_folder_source());
    if (build_info::fetch_flag("debug", "net_loopback", false)) {
        net::install_transport(net::loopback_transport(net::macos::local_names()));
        get_log("net: in-process loopback");
    } else {
        net::install_transport(net::macos::transport());
        get_log("net: macOS IPv4 UDP transport");
    }
    script::keep_qb_names(true);
    script::trace_hooks::hooks().command = &trace_menu_startup;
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
    sys::WindowApi window_api = sys::WindowApi::kMetal;
#ifdef THUG2_VULKAN
    char renderer[32]{};
    build_info::fetch_text(build_info::kGraphics, "renderer", "vulkan", renderer, sizeof(renderer));
    if (text::compare_caseless(renderer, "metal") != 0) window_api = sys::WindowApi::kVulkan;
#endif
    // Consume the renderer switch here so the retail game's command-line parsing sees its usual arguments.
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--metal") {
            window_api = sys::WindowApi::kMetal;
            for (int j = i; j < argc; ++j) argv[j] = argv[j+1];
            --argc;
            break;
        }
    }
    if (window_api == sys::WindowApi::kMetal) {
        render::install_gpu(render::metal::gpu());
        render::install_gpu_context(render::metal::context());
        render::install_ui_backend(render::metal::ui_backend());
    }
#ifdef THUG2_VULKAN
    else {
        render::vulkan::configure({.cache_folder = build_info::executable_directory(),
                                   .validation = build_info::fetch_flag("Graphics", "vulkan_validation", false)});
        render::install_gpu(render::vulkan::gpu());
        render::install_gpu_context(render::vulkan::gpu_context());
        render::install_ui_backend(render::vulkan::ui_backend());
    }
#endif
    sys::run_startup_initialisers();
    net::set_up_online_hosts();
    net::set_up_online_identity();
#ifdef THUG2_MACOS_GAMESPY
    // GP initialization in the game startup requires a completed SDK availability check.
    game_spy::start_available_check(net::get_game_name());
    int availability = 0;
    while ((availability = game_spy::available_check_think()) == 0) {
        SDL_Delay(10);
    }
    get_log("GameSpy: startup availability result %d", availability);
#endif
    os_layer::init_events();
    os_layer::register_event_handler([](SDL_Event* event) {
        if (event->type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED && sys::sdl_window() &&
            event->window.windowID == SDL_GetWindowID(sys::sdl_window()) && render::gpu_context().ready()) {
            frame_loop::request_back_buffer_size({.width = event->window.data1, .height = event->window.data2});
        }
        if (event->type == SDL_EVENT_QUIT && !ext::holds_quit()) {
            render::engine_parts().set_quit_requested(true);
        }
    });
    if (!sys::create_sdl_window(window_api)) {
        SDL_Log("Could not open game window: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    if (window_api == sys::WindowApi::kMetal && !render::metal::attach_window(sys::sdl_window())) {
        SDL_Log("Could not create Metal view: %s", SDL_GetError());
        render::metal::detach_window();
        SDL_DestroyWindow(sys::sdl_window());
        SDL_Quit();
        return 1;
    }
    audio::set_sound_device(audio::device().open(sys::sdl_window()));
    script::init_script_patches();
    render::load_glyph_settings();
    render::load_graphics_settings();
    input::add_source(sio::sdl_source());
    os_layer::init_input(true);
    const int result = sys::game_main(argc, argv);
    close_audio();
    if (window_api == sys::WindowApi::kMetal) render::metal::detach_window();
    SDL_DestroyWindow(sys::sdl_window());
    SDL_Quit();
    return result;
}
