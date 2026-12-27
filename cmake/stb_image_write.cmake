# --- stb_image_write 1.16 (Sean Barrett, public domain or MIT, see THIRD_PARTY_NOTICES.md) ---------
# The screenshot key's PNG writer (src/platform/screenshot_files.cpp): the stb repository at commit 1ee679c (2021-07-12, stb_image_write's last change), headers only.
FetchContent_Declare(stb
    URL https://github.com/nothings/stb/archive/1ee679ca2ef753a528db5ba6801e1067b40481b8.tar.gz
    URL_HASH SHA256=be9842d207353c89c0b970d618030fe98a944ab3fe1374534cba1b8e934bfdd7
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(stb)
# Its implementation compiled on its own, as the other fetched code is: the game's file includes only its declarations.
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/stb_image_write_impl.cpp
    CONTENT "#define STB_IMAGE_WRITE_IMPLEMENTATION\n#define STBI_WRITE_NO_STDIO\n#include \"stb_image_write.h\"\n")
add_library(stb_image_write STATIC ${CMAKE_BINARY_DIR}/stb_image_write_impl.cpp)
target_include_directories(stb_image_write PUBLIC ${stb_SOURCE_DIR})
target_compile_options(stb_image_write PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/W0>)
# stb_image 2.27 from the same checkout, PNG only: the level editor's level card picture read back
# (src/engine/ui/ui_backend.cpp load_png).
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/stb_image_impl.cpp
    CONTENT "#define STB_IMAGE_IMPLEMENTATION\n#define STBI_ONLY_PNG\n#define STBI_NO_STDIO\n#include \"stb_image.h\"\n")
add_library(stb_image STATIC ${CMAKE_BINARY_DIR}/stb_image_impl.cpp)
target_include_directories(stb_image PUBLIC ${stb_SOURCE_DIR})
