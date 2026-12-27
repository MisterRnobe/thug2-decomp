enable_language(OBJCXX)
add_library(thug2_gpu_metal STATIC metal_backend.mm metal_resources.mm metal_draw.mm metal_ui.mm metal_jpeg.mm
    "${imgui_SOURCE_DIR}/backends/imgui_impl_metal.mm")
set_target_properties(thug2_gpu_metal PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES)
target_compile_options(thug2_gpu_metal PRIVATE -fobjc-arc)
target_link_libraries(thug2_gpu_metal PUBLIC thug2_engine PRIVATE SDL3::SDL3 imgui_backends "-framework Foundation"
    "-framework CoreGraphics" "-framework ImageIO" "-framework Metal" "-framework QuartzCore")
# Embed the MSL source for Apple's runtime compiler. The game also runs outside an app bundle.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS game.metal metal_uniforms.h)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/metal_uniforms.h" METAL_UNIFORMS)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/game.metal" METAL_SHADERS)
set(THUG2_METAL_SOURCE "${METAL_UNIFORMS}
${METAL_SHADERS}")
configure_file(shader_source.h.in shader_source.h @ONLY)
target_include_directories(thug2_gpu_metal PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
