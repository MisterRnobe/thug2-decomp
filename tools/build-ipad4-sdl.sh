#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=out/ipad4
mkdir -p "$out" out/deps/sdl3
if [[ ! -f "$out/sdl.tar.gz" ]]; then
    curl -fsSL https://codeload.github.com/libsdl-org/SDL/tar.gz/refs/tags/release-3.4.22 -o "$out/sdl.tar.gz"
fi
echo "57f2e10625fcc9190e3393d1c28dc9162e86c72414c50fff679d3e3c3519c349  $out/sdl.tar.gz" | shasum -a 256 -c -
tar -xzf "$out/sdl.tar.gz" --strip-components=1 -C out/deps/sdl3
# The last SDK with ARMv7 libraries predates the iOS 16 UIKit declarations.
python3 - <<'PY'
from pathlib import Path
for name in ['SDL_uikitappdelegate.m', 'SDL_uikitmodes.m']:
    path = Path('out/deps/sdl3/src/video/uikit') / name
    source = path.read_text()
    start = source.index('    if (@available(iOS 16.0, *)) {')
    end = source.index('\n    }', start) + 6
    path.write_text(source[:start] + source[end:])
for name in ['SDL_uikitviewcontroller.m', 'SDL_uikitvideo.m']:
    path = Path('out/deps/sdl3/src/video/uikit') / name
    lines = path.read_text().splitlines(True)
    path.write_text(''.join(('    if (@available(iOS 11.0, *)) { ' + line.strip() + ' }\n')
                            if 'setNeedsUpdateOf' in line else line for line in lines))
PY
cmake -S out/deps/sdl3 -B "$out/sdl-build" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/ipad4-toolchain.cmake" -DCMAKE_BUILD_TYPE=Release \
    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_METAL=OFF -DSDL_VULKAN=OFF \
    -DSDL_GPU=OFF -DSDL_RENDER=OFF -DSDL_TEST_LIBRARY=OFF
cmake --build "$out/sdl-build" -j 6
