#!/bin/bash
set -eu
cd "$(dirname "$0")"
legacy="${LEGACY_XCODE:-$HOME/Downloads/Xcode.app}/Contents/Developer"
clang++ -O3 -std=c++17 -ffp-contract=off -fno-vectorize -fno-slp-vectorize -arch armv7 -miphoneos-version-min=10.0 -mfpu=neon -isysroot "$legacy/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS.sdk" -c hiz.cpp -o hiz.o
clang++ -arch armv7 -miphoneos-version-min=10.0 -isysroot "$legacy/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS.sdk" -B"$legacy/Toolchains/XcodeDefault.xctoolchain/usr/bin" hiz.o -o hiz
ldid -S hiz
