#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
legacy="${LEGACY_XCODE:-$HOME/Downloads/Xcode.app}/Contents/Developer"
modern="$(xcrun --sdk iphoneos --show-sdk-path)"
mkdir -p out/ipad4
flags=(-arch armv7 -miphoneos-version-min=10.0 -isysroot "$legacy/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS.sdk")
objects=()
for source in tools/tests/ipad4-dxt.cpp src/engine/gfx/texel_decode.cpp src/base/core/checked_index.cpp src/formats/texture_format.cpp; do
    obj="out/ipad4/test-${source##*/}.o"
    xcrun clang++ "${flags[@]}" -std=c++20 -O3 -nostdinc++ -isystem "$modern/usr/include/c++/v1" \
        -Isrc -Iout/deps/gsl/include -c "$source" -o "$obj"
    objects+=("$obj")
done
xcrun clang++ "${flags[@]}" -B"$legacy/Toolchains/XcodeDefault.xctoolchain/usr/bin" \
    "${objects[@]}" -o out/ipad4/dxt-test-armv7
ldid -S out/ipad4/dxt-test-armv7
