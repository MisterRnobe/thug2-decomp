add_library(thug2_app OBJECT
    component_types.cpp
    startup.cpp
    startup_init.cpp
    command_table.cpp
)

if(APPLE)
    target_link_libraries(thug2_app PRIVATE thug2_engine SDL3::SDL3)
    enable_language(OBJCXX)
    add_executable(thug2_launcher MACOSX_BUNDLE macos_launcher.mm)
    set_target_properties(thug2_launcher PROPERTIES OUTPUT_NAME "THUG2 Launcher" OBJCXX_STANDARD 20)
    target_link_libraries(thug2_launcher PRIVATE thug2_engine "-framework AppKit")
    target_compile_options(thug2_launcher PRIVATE -fobjc-arc)
    target_compile_definitions(thug2_launcher PRIVATE THUG2_PROJECT_DIR="${PROJECT_SOURCE_DIR}")
    if(THUG2_VULKAN)
        target_compile_definitions(thug2_launcher PRIVATE THUG2_VULKAN)
    endif()
    set(game_sprite "${PROJECT_SOURCE_DIR}/out/macos-game-data/Data/images/MainmenuSprites/THUG_2.img.xbx")
    if(EXISTS "${game_sprite}")
        add_executable(thug2_icon macos_dock.mm)
        set_target_properties(thug2_icon PROPERTIES OBJCXX_STANDARD 20)
        target_compile_options(thug2_icon PRIVATE -fobjc-arc)
        target_link_libraries(thug2_icon PRIVATE thug2_formats "-framework AppKit" "-framework CoreGraphics")
        set(game_icon "${CMAKE_CURRENT_BINARY_DIR}/THUG2.icns")
        add_custom_command(OUTPUT "${game_icon}"
            COMMAND thug2_icon "${game_sprite}" "${CMAKE_CURRENT_BINARY_DIR}/THUG2.iconset"
            COMMAND iconutil -c icns "${CMAKE_CURRENT_BINARY_DIR}/THUG2.iconset" -o "${game_icon}"
            DEPENDS thug2_icon "${game_sprite}" VERBATIM)
        set_source_files_properties("${game_icon}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    endif()
    set(menu_source "${PROJECT_SOURCE_DIR}/out/macos-game-data/Data/fonts/small.fnt.xbx")
    if(EXISTS "${menu_source}")
        set(menu_baker "${PROJECT_SOURCE_DIR}/tools/bake-menu-font.swift")
        set(menu_ttf "${PROJECT_SOURCE_DIR}/localization/fonts/anton/Anton-Regular.ttf"
            CACHE FILEPATH "Menu typeface with Latin and Russian glyphs")
        set(menu_font "${CMAKE_CURRENT_BINARY_DIR}/ru-small.fnt")
        set(menu_license "${PROJECT_SOURCE_DIR}/localization/fonts/anton/OFL.txt")
        add_custom_command(OUTPUT "${menu_font}"
            COMMAND xcrun --sdk macosx swift "${menu_baker}" "${menu_source}" "${menu_ttf}" "${menu_font}"
            DEPENDS "${menu_baker}" "${menu_source}" "${menu_ttf}" VERBATIM)
        set_source_files_properties("${menu_font}" "${menu_license}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    endif()
    add_executable(thug2_macos_game MACOSX_BUNDLE macos_game_main.cpp ${game_icon} ${menu_font} ${menu_license})
    set(game_name "Tony Hawk’s Underground 2")
    set_target_properties(thug2_macos_game PROPERTIES OUTPUT_NAME "${game_name}"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/macos_game.plist")
    target_compile_definitions(thug2_macos_game PRIVATE THUG2_PROJECT_DIR="${PROJECT_SOURCE_DIR}")
    # Launch by the actual bundle path. A symlink leaves the Dock label set to argv[0].
    set(game_entry "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/thug2-decomp")
    configure_file(macos_start.sh.in "${game_entry}.new" @ONLY
        FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
    file(RENAME "${game_entry}.new" "${game_entry}")
    add_custom_target(thug2-decomp DEPENDS thug2_macos_game)
    add_dependencies(thug2_macos_game thug2_launcher)
    if(THUG2_GAMESPY_SDK)
        target_compile_definitions(thug2_macos_game PRIVATE THUG2_MACOS_GAMESPY)
    endif()
    target_link_options(thug2_macos_game PRIVATE "LINKER:-dead_strip")
    target_link_libraries(thug2_macos_game PRIVATE thug2_app thug2_gpu_metal thug2_media_ffmpeg thug2_os_macos thug2_script_qb thug2_game thug2_render_pc SDL3::SDL3)
    if(THUG2_VULKAN)
        find_file(THUG2_MOLTENVK_LIBRARY NAMES libMoltenVK.dylib
            HINTS "$ENV{VULKAN_SDK}/lib" "$ENV{ANDROID_HOME}/emulator/lib64/vulkan"
            PATH_SUFFIXES lib)
        if(THUG2_MOLTENVK_LIBRARY)
            configure_file("${THUG2_MOLTENVK_LIBRARY}" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/libMoltenVK.dylib" COPYONLY)
        endif()
        target_link_libraries(thug2_macos_game PRIVATE thug2_gpu_vulkan)
        target_compile_definitions(thug2_macos_game PRIVATE THUG2_VULKAN)
    endif()
    return()
endif()

# The app (src/app): the composition root, which may include every layer but the level editor's:
# - thug2-decomp.exe (target thug2), the game built from this source, with the new front end and the dev tools. It
#   runs from the game folder of the player's own THUG2 install (its Data folder): README.md "Building and running".
# - The level editor is a plugin (src/editor: plugins\thug2-level-editor.dll, engine/ext/plugin.h) the exe loads at
#   start-up when it is there; the exe exports the engine API it calls (the functions marked THUG2_API,
#   base/core/api.h, and Dear ImGui's) - ENABLE_EXPORTS: thug2-decomp.lib, the import library the plugin links.
# WinMain, the start-up, the main loop, the command and component tables are the object library thug2_app; the exe
# adds its extensions (app/extensions.h: extensions.cpp, the editor's slot without the plugin: no_editor.cpp).
target_sources(thug2_app PRIVATE
    main.cpp
    pc_setup.cpp
    winmain.cpp
    look_compare.cpp
    renderer_choice.cpp
    settings_report.cpp
    settings_capabilities.cpp
    encode_video.cpp
    clip_frames.cpp
    recommend_settings.cpp
)
# The layers the shared start-up composes (the backends it installs, the game and below).
target_link_libraries(thug2_app PUBLIC thug2_game thug2_render_pc thug2_gpu_d3d9
                                       thug2_audio_dsound thug2_media_ffmpeg thug2_input_dinput thug2_fs_win32 thug2_net_winsock
                                       thug2_script_qb thug2_engine
                                       thug2_wire thug2_formats thug2_platform thug2_base)
# The Vulkan backend (src/gpu_vulkan): installed by app/renderer_choice.cpp with renderer=vulkan.
if(THUG2_VULKAN)
    target_link_libraries(thug2_app PUBLIC thug2_gpu_vulkan)
    target_compile_definitions(thug2_app PRIVATE THUG2_VULKAN)
endif()

add_executable(thug2 WIN32
    extensions.cpp
    settings_appliers.cpp
    no_editor.cpp
    start_up.rc
)
set_target_properties(thug2 PROPERTIES OUTPUT_NAME thug2-decomp ENABLE_EXPORTS ON)
# Every layer, highest first (the libraries bring the system and third-party libraries they need). The platform layer
# whole: some of what it exports is for the plugin alone (platform/child_process.h, folder_dialog.h - the level
# editor's Import Level), which the exe itself never calls, and a static library's unreferenced objects aren't linked.
target_link_libraries(thug2 PRIVATE thug2_app thug2_frontend thug2_devtools thug2_game thug2_render_pc thug2_gpu_d3d9
                                    thug2_audio_dsound thug2_media_ffmpeg thug2_input_dinput thug2_fs_win32 thug2_net_winsock
                                    thug2_script_qb thug2_engine
                                    thug2_wire thug2_formats $<LINK_LIBRARY:WHOLE_ARCHIVE,thug2_platform> thug2_base)
# The DLLs the exe needs, next to it: d3dx9_43.dll (the package's Microsoft-distributable runtime; see
# THIRD_PARTY_NOTICES.md), SDL3.dll and SDL's controller mappings.
add_custom_command(TARGET thug2 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${THUG2_D3DX9_NATIVE}/release/bin/${THUG2_ARCH}/D3DX9_43.dll" "$<TARGET_FILE_DIR:thug2>/d3dx9_43.dll"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${sdl3_SOURCE_DIR}/lib/${THUG2_ARCH}/SDL3.dll" "$<TARGET_FILE_DIR:thug2>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${THUG2_CONTROLLER_DB}" "$<TARGET_FILE_DIR:thug2>"
    COMMENT "Copying d3dx9_43.dll, SDL3.dll and gamecontrollerdb.txt next to thug2-decomp.exe")
# The exe's hardening (ASLR, DEP, CFG, /GS, /SAFESEH on x86 - the root CMakeLists.txt), read from its PE headers after
# each link: the build fails when one is lost (tools/hardening.ts), when Node is found. MSVC only (GCC: its own flags).
find_program(THUG2_NODE node)
if(MSVC AND THUG2_NODE)
    add_custom_command(TARGET thug2 POST_BUILD
        COMMAND "${THUG2_NODE}" "${CMAKE_SOURCE_DIR}/tools/hardening.ts" $<TARGET_FILE:thug2>
        COMMENT "Checking thug2-decomp.exe's hardening flags")
endif()
# FFmpeg's DLLs (the FFmpeg movie codec's, when tools/ffmpeg/build_ffmpeg.ts has built them: cmake/ffmpeg.cmake).
if(THUG2_FFMPEG_DLLS)
    add_custom_command(TARGET thug2 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${THUG2_FFMPEG_DLLS} "$<TARGET_FILE_DIR:thug2>"
        COMMENT "Copying FFmpeg's DLLs next to thug2-decomp.exe")
endif()
# NOT ORIGINAL - the upscalers' DLLs (FSR, Streamline / DLSS: cmake/upscalers.cmake), loaded at run time from here.
if(THUG2_UPSCALER_DLLS)
    add_custom_command(TARGET thug2 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${THUG2_UPSCALER_DLLS} "$<TARGET_FILE_DIR:thug2>"
        COMMENT "Copying the upscalers' DLLs next to thug2-decomp.exe")
endif()

# The C runtime's DLLs (the C runtime is a DLL: the root CMakeLists.txt): a Release build copies the ones the exe and
# the plugin import - the Visual C++ redistributable's files, from the compiler's own redist folder - next to the exe,
# so the game needs no runtime installed. (The Universal C Runtime, ucrtbase.dll, is part of Windows. A Debug build
# uses the debug runtime Visual Studio installs: for this machine only.)
set(THUG2_RUNTIME_DLLS "")
if(MSVC)
    set(redist_root "$ENV{VCToolsRedistDir}")
    if(NOT redist_root)
        # (.../VC/Tools/MSVC/<version>/bin/Host<arch>/<arch>/cl.exe -> .../VC/Redist/MSVC/<version>)
        get_filename_component(tools_version_dir "${CMAKE_CXX_COMPILER}/../../../.." ABSOLUTE)
        get_filename_component(tools_version "${tools_version_dir}" NAME)
        get_filename_component(redist_root "${tools_version_dir}/../../../Redist/MSVC/${tools_version}" ABSOLUTE)
    endif()
    file(GLOB redist_crt LIST_DIRECTORIES TRUE "${redist_root}/${THUG2_ARCH}/Microsoft.VC*.CRT")
    set(runtime_names vcruntime140.dll msvcp140.dll)
    if(THUG2_ARCH STREQUAL "x64")
        list(APPEND runtime_names vcruntime140_1.dll)
    endif()
    foreach(name IN LISTS runtime_names)
        if(redist_crt AND EXISTS "${redist_crt}/${name}")
            list(APPEND THUG2_RUNTIME_DLLS "${redist_crt}/${name}")
        endif()
    endforeach()
    list(LENGTH runtime_names wanted)
    list(LENGTH THUG2_RUNTIME_DLLS found)
    if(NOT found EQUAL wanted)
        set(THUG2_RUNTIME_DLLS "")
        message(STATUS "The Visual C++ runtime's DLLs aren't in ${redist_root}/${THUG2_ARCH}: a Release build won't "
                       "copy them next to the exe (the game then needs the Visual C++ redistributable installed)")
    endif()
endif()
if(THUG2_RUNTIME_DLLS)
    add_custom_command(TARGET thug2 POST_BUILD
        COMMAND "$<$<NOT:$<CONFIG:Debug>>:${CMAKE_COMMAND};-E;copy_if_different;${THUG2_RUNTIME_DLLS};$<TARGET_FILE_DIR:thug2>>"
        COMMAND_EXPAND_LISTS
        COMMENT "Copying the C runtime's DLLs next to thug2-decomp.exe (a Release build)")
endif()

# When the game folder exists (THUG2_DEPLOY_DIR: the root CMakeLists.txt), every build copies the exe, its PDB and
# the DLLs above into it.
if(EXISTS "${THUG2_DEPLOY_DIR}")
    add_custom_command(TARGET thug2 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:thug2> $<TARGET_PDB_FILE:thug2> "${THUG2_DEPLOY_DIR}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${THUG2_D3DX9_NATIVE}/release/bin/${THUG2_ARCH}/D3DX9_43.dll" "${THUG2_DEPLOY_DIR}/d3dx9_43.dll"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${sdl3_SOURCE_DIR}/lib/${THUG2_ARCH}/SDL3.dll" "${THUG2_DEPLOY_DIR}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${THUG2_CONTROLLER_DB}" "${THUG2_DEPLOY_DIR}"
        COMMENT "Copying thug2-decomp.exe and its DLLs into ${THUG2_DEPLOY_DIR}")
    if(THUG2_FFMPEG_DLLS)
        add_custom_command(TARGET thug2 POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${THUG2_FFMPEG_DLLS} "${THUG2_DEPLOY_DIR}"
            COMMENT "Copying FFmpeg's DLLs into ${THUG2_DEPLOY_DIR}")
    endif()
    if(THUG2_UPSCALER_DLLS)
        add_custom_command(TARGET thug2 POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${THUG2_UPSCALER_DLLS} "${THUG2_DEPLOY_DIR}"
            COMMENT "Copying the upscalers' DLLs into ${THUG2_DEPLOY_DIR}")
    endif()
    if(THUG2_RUNTIME_DLLS)
        add_custom_command(TARGET thug2 POST_BUILD
            COMMAND "$<$<NOT:$<CONFIG:Debug>>:${CMAKE_COMMAND};-E;copy_if_different;${THUG2_RUNTIME_DLLS};${THUG2_DEPLOY_DIR}>"
            COMMAND_EXPAND_LISTS
            COMMENT "Copying the C runtime's DLLs into ${THUG2_DEPLOY_DIR} (a Release build)")
    endif()
endif()
