#!/bin/bash
set -euo pipefail
d=$1
t=tools/ipad4-render-bench
h=$t/tour
mkdir -p "$d"/{bin,prep,run}
for src in "$t/cube_probe.cpp" "$t/far-mesh.cpp" "$t/hiz/export.cpp" "$h/export_all.cpp"; do
 clang++ -O3 -std=c++20 -Isrc -Iout/deps/gsl/include "$src" src/base/core/checked_index.cpp -o "$d/bin/$(basename "$src" .cpp)"
done
for name in heading check; do
 clang++ -O3 -std=c++20 -Isrc "$h/$name.cpp" -o "$d/bin/$name"
done
for route in "$h"/routes/*.route; do
 cp "$route" "$d/prep/"
done
cmake --build out/build/ipad4 --target thug2_ios -j 8
cp out/build/ipad4/THUG2.app/THUG2 "$d/prep/THUG2"
ldid -S "$d/prep/THUG2"
cp "$d/prep/THUG2" "$d/run/THUG2"
