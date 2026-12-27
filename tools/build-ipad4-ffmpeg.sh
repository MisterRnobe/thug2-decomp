#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
out="$PWD/out/ipad4"
mkdir -p "$out/ffmpeg"
if [[ ! -f "$out/ffmpeg.tar.xz" ]]; then
    curl -fsSL https://ffmpeg.org/releases/ffmpeg-7.1.5.tar.xz -o "$out/ffmpeg.tar.xz"
fi
echo "de668509caf9e35e3cd162473441fdb29538c6d96ed080292b3cf9e6fc5d558f  $out/ffmpeg.tar.xz" | shasum -a 256 -c -
cd "$out/ffmpeg"
tar -xf ../ffmpeg.tar.xz --strip-components=1
legacy="${LEGACY_XCODE:-$HOME/Downloads/Xcode.app}/Contents/Developer"
export PATH="$legacy/Toolchains/XcodeDefault.xctoolchain/usr/bin:$PATH"
sdk="$legacy/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS.sdk"
./configure --prefix="$out/ffmpeg-armv7" --enable-pic --enable-cross-compile --target-os=darwin \
    --arch=arm --cpu=cortex-a9 --cc=clang --sysroot="$sdk" \
    --extra-cflags="-arch armv7 -miphoneos-version-min=10.0" \
    --extra-ldflags="-arch armv7 -miphoneos-version-min=10.0" \
    --disable-everything --disable-autodetect --disable-programs --disable-doc --disable-network \
    --disable-avdevice --disable-avfilter --disable-swresample --disable-asm \
    --enable-protocol=file --enable-demuxer=bink,mov --enable-decoder=bink,binkaudio_dct,binkaudio_rdft,h264,mpeg4
make clean
make -j10 install
