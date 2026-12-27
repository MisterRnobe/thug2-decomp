# iPad 4 software occlusion replay

From repository root, set t to tools/ipad4-render-bench/hiz and d to out/ipad4/bench/hiz. Requires the original level and the existing NO guarded v2 and vcheck diagnostic logs, masks and inventory.

```sh
t=tools/ipad4-render-bench/hiz
d=out/ipad4/bench/hiz
mkdir -p "$d"
cp "$t"/{build.sh,run.sh,hiz.cpp,summary.py} "$d/"
clang++ -O3 -std=c++20 -Isrc -Iout/deps/gsl/include "$t/export.cpp" src/base/core/checked_index.cpp -o "$d/export"
"$d/export" out/macos-game-data/Data/levels/NO/NO.scn.xbx > "$d/tris"
python3 "$t/pack.py" "$d"
bash "$d/build.sh"
(cd "$d" && clang++ -O3 -std=c++17 -ffp-contract=off -fno-vectorize -fno-slp-vectorize hiz.cpp -o host && ./host *.bin >host.csv)
ios=../ipad4-display/tools/ios
"$ios" status
"$ios" --task "THUG2 CPU occlusion replay" ipad usb run /bin/bash "$d/run.sh"
(cd "$d" && python3 summary.py)
```

The fixed input is the recorded opaque draw queue with unique static mesh matches. PVS=1 also removes the matching 2 m cell mask before timing. Unknown ownership has a separate counter. Geometry is selected without using the pixel counts. Those counts are used only for scoring after timing. The input snapshots exclude late draws and particles. Each repetition rebuilds depth from world-space triangles, optionally reduces a min pyramid of inverse depth and tests projected AABBs. The proxy uses opaque triangles of at least one square metre. Far=0 limits occluders to 60 m forward depth. Far=1 removes the limit. The horizontal axis points from the camera towards the rider, focal length is 0.35 times the width. The full view matrix was not captured. A box crossing the auxiliary view boundary always survives. Strict=0 uses pixel centres and expands tested rectangles by one pixel. Strict=1 requires all four pixel corners within a single triangle and stores the farthest corner depth. Both use a one metre gap. Hi-Z tests a superset of the rectangle in one coarser mip. No CPU BVH traversal is included.

Per configuration, 4 warmups then 31 timed repeats. Phase timings refer to the median-total sample. The four key views get a second run. Summary averages their medians equally over both runs. Removed4 sums confirmed zero-pixel removals across the four views. Bad15 and pixels15 count lost visible meshes and their ID coverage across 15 views. Unknown15 has no confirmed ownership. This measures marginal cost on warm inputs, excluding queue generation, initial geometry extraction, simulation and GPU savings. It cannot predict live FPS or guarantee correctness between samples.
