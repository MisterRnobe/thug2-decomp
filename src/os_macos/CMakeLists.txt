add_library(thug2_os_macos STATIC
    sdl_audio.cpp
    macos_disk.cpp
    macos_transport.cpp
)
target_include_directories(thug2_os_macos PUBLIC "${PROJECT_SOURCE_DIR}/src")
target_compile_features(thug2_os_macos PUBLIC cxx_std_20)
target_link_libraries(thug2_os_macos PUBLIC thug2_engine PRIVATE SDL3::SDL3)
