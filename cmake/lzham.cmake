# --- LZHAM 1.0 (Rich Geldreich; public domain, earlier releases MIT - see THIRD_PARTY_NOTICES.md) -----------------
# THUGPRO's compression method 3 on the wire (src/engine/net/net_lzham.cpp: the THUGPRO peer mode, register TP-R11):
# lzham_codec at commit d379b1f (master, LZHAM_DLL_VERSION 0x1010 - the same codec THUGPRO builds in), the codec's
# own sources compiled here as a static library, single-threaded (no helper threads are ever asked for).
FetchContent_Declare(lzham
    URL https://github.com/richgel999/lzham_codec/archive/d379b1f9121e2197881c61cfc4713c78848bdfe7.tar.gz
    URL_HASH SHA256=34931869697f2afb6d5880438ca313f61ddb6cb4c8fcea947cad1aaaf88dd8c2
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR no-cmake) # sources only: the codec's own CMake files are for gcc
FetchContent_MakeAvailable(lzham)

if(APPLE)
    # The pinned release uses an obsolete libc++ trait and x86 assembly on all Macs.
    # Patch a build-local copy, including when FetchContent uses a developer's checkout.
    set(lzham_upstream "${lzham_SOURCE_DIR}")
    set(lzham_SOURCE_DIR "${CMAKE_CURRENT_BINARY_DIR}/lzham-macos")
    file(COPY "${lzham_upstream}/include" "${lzham_upstream}/lzhamcomp"
              "${lzham_upstream}/lzhamdecomp" "${lzham_upstream}/lzhamlib"
         DESTINATION "${lzham_SOURCE_DIR}")
    function(lzham_macos_replace file before after)
        file(READ "${lzham_SOURCE_DIR}/lzhamdecomp/${file}" contents)
        string(REPLACE "${before}" "${after}" contents "${contents}")
        file(CONFIGURE OUTPUT "${lzham_SOURCE_DIR}/lzhamdecomp/${file}" CONTENT "${contents}" @ONLY)
    endfunction()
    lzham_macos_replace(lzham_traits.h "std::__is_pod<T>::__value" "__is_pod(T)")
    lzham_macos_replace(lzham_platform.cpp "__asm {int 3}" "__builtin_debugtrap();")
    lzham_macos_replace(lzham_platform.h [=[asm("int $3");]=] "__builtin_debugtrap();")
    lzham_macos_replace(lzham_platform.h [=[   __asm__ __volatile__("pause");]=]
        [=[#if defined(__aarch64__)
   __asm__ __volatile__("yield");
#else
   __asm__ __volatile__("pause" ::: "memory");
#endif]=])
endif()

file(GLOB LZHAM_DECOMP_SOURCES ${lzham_SOURCE_DIR}/lzhamdecomp/*.cpp)
if(WIN32)
    set(lzham_threading lzham_win32_threading.cpp)
else()
    find_package(Threads REQUIRED)
    set(lzham_threading lzham_pthreads_threading.cpp)
endif()
add_library(lzham STATIC
    ${LZHAM_DECOMP_SOURCES}
    ${lzham_SOURCE_DIR}/lzhamcomp/lzham_lzbase.cpp
    ${lzham_SOURCE_DIR}/lzhamcomp/lzham_lzcomp.cpp
    ${lzham_SOURCE_DIR}/lzhamcomp/lzham_lzcomp_internal.cpp
    ${lzham_SOURCE_DIR}/lzhamcomp/lzham_lzcomp_state.cpp
    ${lzham_SOURCE_DIR}/lzhamcomp/lzham_match_accel.cpp
    ${lzham_SOURCE_DIR}/lzhamcomp/${lzham_threading}
    ${lzham_SOURCE_DIR}/lzhamlib/lzham_lib.cpp)
target_include_directories(lzham PUBLIC ${lzham_SOURCE_DIR}/include
    PRIVATE ${lzham_SOURCE_DIR}/lzhamdecomp ${lzham_SOURCE_DIR}/lzhamcomp)
if(MSVC)
    target_compile_options(lzham PRIVATE /W0)
endif()
if(NOT WIN32)
    target_link_libraries(lzham PRIVATE Threads::Threads)
endif()
