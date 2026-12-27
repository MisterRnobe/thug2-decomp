#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
legacy="${LEGACY_XCODE:-$HOME/Downloads/Xcode.app}/Contents/Developer"
modern="$(xcrun --sdk iphoneos --show-sdk-path)"
mkdir -p out/ipad4
flags=(-arch armv7 -miphoneos-version-min=10.0 -isysroot "$legacy/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS.sdk")
xcrun clang++ "${flags[@]}" -c -std=c++20 -ffp-contract=off -O3 \
    -nostdinc++ -isystem "$modern/usr/include/c++/v1" -Isrc src/tests/mobile_objects_check.cpp \
    -o out/ipad4/objects-test.o
xcrun clang++ "${flags[@]}" -B"$legacy/Toolchains/XcodeDefault.xctoolchain/usr/bin" out/ipad4/objects-test.o -o out/ipad4/objects-test-armv7
ldid -S out/ipad4/objects-test-armv7
