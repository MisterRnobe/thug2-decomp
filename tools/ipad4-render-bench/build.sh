#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=out/ipad4/bench
mkdir -p "$d"
# Reuse the diagnostic route definitions without linking UIKit or the game.
for m in BA BO BE; do
    sed -n '/static constexpr Leg legs\[\] = {/,/^ *};/p' src/os_ios/engine_entry.cpp |
        clang -E -P -x c -DIPAD_ROUTE_$m - | sed "s/Leg legs/Leg $m/" >> "$d/routes.tmp.$$"
done
mv "$d/routes.tmp.$$" "$d/routes.h"
args=( -std=c++20 -ffp-contract=off -Isrc -Iout/deps/gsl/include -I"$d" tools/ipad4-render-bench/main.cpp src/render_mobile/visibility.cpp src/render_mobile/geometry.cpp src/base/core/checked_index.cpp)
if [[ ${1:-} == --host ]]; then
    clang++ -O3 "${args[@]}" -o "$d/host"
    exit
fi
legacy="${LEGACY_XCODE:-$HOME/Downloads/Xcode.app}/Contents/Developer"
sdk=$(xcrun --sdk iphoneos --show-sdk-path)
flags=(-arch armv7 -miphoneos-version-min=10.0 -mfpu=neon
    -isysroot "$legacy/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS.sdk")
root=$PWD
cd "$d"
xcrun clang++ "${flags[@]}" -c -O3 -nostdinc++ -isystem "$sdk/usr/include/c++/v1" \
    -std=c++20 -ffp-contract=off -I. -I"$root/src" -I"$root/out/deps/gsl/include" "$root/tools/ipad4-render-bench/main.cpp" "$root/src/render_mobile/visibility.cpp" "$root/src/render_mobile/geometry.cpp" "$root/src/base/core/checked_index.cpp"
xcrun clang++ "${flags[@]}" -B"$legacy/Toolchains/XcodeDefault.xctoolchain/usr/bin" main.o visibility.o geometry.o checked_index.o -o render-bench
ldid -S render-bench
