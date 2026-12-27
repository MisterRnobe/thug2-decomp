# The platform layer (src/platform): the OS and SDK side - the SDL window and its event pump, the run log and crash
# reports, the C runtime's game-visible parts, the settings file, the registry,
# the GameSpy SDK's glue (the SDK keeps its own Winsock sockets), D3DX and the screenshot files. It includes nothing of the project but base (tools/layers.ts
# checks it); what the game does on its events and with its devices is passed in or handed back by app/ (WinMain,
# the start-up).
add_library(thug2_platform STATIC gamespy_nick.cpp sdl_events.cpp sdl_keys.cpp process_flags.cpp
    debug_log.cpp platform_config.cpp
    crt.cpp frame_profile.cpp latency_probe.cpp test_workspace.cpp run_log.cpp)
if(NOT APPLE OR THUG2_VULKAN)
    target_sources(thug2_platform PRIVATE screenshot_files.cpp)
endif()
if(THUG2_GAMESPY_SDK)
    target_sources(thug2_platform PRIVATE gamespy.cpp)
    if(APPLE)
        target_link_libraries(thug2_platform PRIVATE gamespy_sdk)
    else()
        target_link_libraries(thug2_platform PUBLIC gamespy_sdk)
    endif()
elseif(APPLE)
    target_sources(thug2_platform PRIVATE gamespy_offline.cpp)
endif()
if(APPLE)
    target_sources(thug2_platform PRIVATE gamma_macos.cpp sdl_window_macos.cpp startup_timeline.cpp apple_loading.cpp)
    target_link_libraries(thug2_platform PUBLIC thug2_base SDL3::SDL3 PRIVATE "-framework CoreFoundation")
    if(THUG2_VULKAN)
        target_link_libraries(thug2_platform PRIVATE stb_image_write)
    endif()
    return()
endif()
target_sources(thug2_platform PRIVATE
    crash.cpp
    mute_audio.cpp
    output_sinks.cpp
    platform_system.cpp
    registry.cpp
    std_streams.cpp
    sdl_window.cpp
    startup_timeline.cpp
    app_window.cpp
    boot_splash.cpp
    boot_tape.cpp
    board_wipe.cpp
    board_wipe_boards.cpp
    board_wipe_scene.cpp
    layered_window.cpp
    spray_paint.cpp
    child_process.cpp
    folder_dialog.cpp
    utf8_text.cpp
)
target_include_directories(thug2_platform PRIVATE "${stb_SOURCE_DIR}")
# sdl3: the window and its events; ole32: the audio session (mute_audio); d3d9, winmm: crt.h's imports;
# stb_image_write: the PNG files; gdiplus, dwmapi: the windows over the game's (boot_splash, board_wipe)
target_link_libraries(thug2_platform PUBLIC thug2_base sdl3 ole32 d3d9 winmm stb_image_write shell32 shlwapi propsys comctl32 gdiplus dwmapi)
# The GameSpy glue (gamespy.cpp: it links the SDK, which links Winsock, ws2_32, itself) - in a configure that builds
# the SDK (THUG2_GAMESPY_SDK: x86 and, since X9, x64).
if(THUG2_GAMESPY_SDK)
    target_sources(thug2_platform PRIVATE gamespy.cpp)
    target_link_libraries(thug2_platform PUBLIC gamespy_sdk)
endif()
