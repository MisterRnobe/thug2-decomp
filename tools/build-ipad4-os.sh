#!/bin/bash
# Build the standalone SGX sampler, independent of the installed game.
set -euo pipefail
cd "$(dirname "$0")/.."
legacy="${LEGACY_XCODE:-$HOME/Downloads/Xcode.app}/Contents/Developer"
mkdir -p out/ipad4
"$legacy/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang" \
    -target armv7-apple-ios10.0 -isysroot "$legacy/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS.sdk" \
    -O2 -Wall -framework Foundation -framework IOKit tools/ipad4-os.m -o out/ipad4/thug2-os
ldid -S out/ipad4/thug2-os
