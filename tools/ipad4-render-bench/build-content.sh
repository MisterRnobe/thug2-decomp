#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=out/ipad4/bench
mkdir -p "$d"
args=(-O3 -std=c++20 -ffp-contract=off -Isrc -Iout/deps/gsl/include)
if [[ ${1:-} == --host ]]; then
    clang++ "${args[@]}" tools/ipad4-render-bench/build_pvs.cpp src/base/core/checked_index.cpp \
        src/formats/collision_format.cpp -o "$d/build-pvs"
    clang++ "${args[@]}" tools/ipad4-render-bench/geometry_lod.cpp src/base/core/checked_index.cpp -o "$d/geometry-lod"
    clang++ "${args[@]}" tools/ipad4-render-bench/bake_layout.cpp src/base/core/checked_index.cpp \
        src/formats/texture_format.cpp src/engine/gfx/texel_decode.cpp -o "$d/bake-layout"
    clang++ "${args[@]}" tools/ipad4-render-bench/skin_layout.cpp src/base/core/checked_index.cpp -o "$d/skin-layout"
    clang++ "${args[@]}" tools/ipad4-render-bench/prepack.cpp src/formats/{pre_format,lzss_unpack}.cpp \
        src/base/core/checked_index.cpp -o "$d/prepack"
    exit
fi
legacy="${LEGACY_XCODE:-$HOME/Downloads/Xcode.app}/Contents/Developer"
modern="$(xcrun --sdk iphoneos --show-sdk-path)"
flags=(-arch armv7 -miphoneos-version-min=10.0 -mfpu=neon
       -isysroot "$legacy/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS.sdk")
for source in tools/ipad4-render-bench/skin_layout.cpp src/base/core/checked_index.cpp; do
    xcrun clang++ "${flags[@]}" -c "${args[@]}" -nostdinc++ -isystem "$modern/usr/include/c++/v1" \
        "$source" -o "$d/content-$(basename "$source" .cpp).o"
done
xcrun clang++ "${flags[@]}" -B"$legacy/Toolchains/XcodeDefault.xctoolchain/usr/bin" \
    "$d/content-skin_layout.o" "$d/content-checked_index.o" -o "$d/skin-layout-armv7"
ldid -S "$d/skin-layout-armv7"
