# Static visibility probe for frozen iPad views

Run from the THUG2 repository root. Requires the original scene files and
the mesh-inventory-20261226 logs and matching far-mesh CSVs, in scene order.

```sh
d=out/ipad4/cube-probe
mkdir -p "$d"
t=tools/ipad4-render-bench
clang++ -O3 -std=c++20 -Isrc -Iout/deps/gsl/include "$t/cube_probe.cpp" src/base/core/checked_index.cpp -o "$d/probe"
python3 "$t/check_cube.py" "$d/probe" 0 0 "$d/raw" > "$d/raw.txt"
python3 "$t/check_cube.py" "$d/probe" 1 60 "$d/guarded" > "$d/guarded.txt"
```

This tests a few cells only. Static candidates use unique scene matches from
the entire mesh list, excluding movers, transformed bounds and untextured
materials. The owners records are only used for scoring. The raw mode
rasterizes both windings. The guarded variant tests one winding and skips
blockers exceeding 60 m along the cube face axis. Distant targets remain
eligible. This is a heuristic, not a proof of permanent opacity or sidedness.

0 m is the recorded eye alone. Others are world-aligned XZ cells in metres
with half-height in Y. Intersect the hidden sets at 27 grid samples per cell.
The 16 extra random samples use the same rasterizer to detect instability.
Only the original camera in each scene has device pixel ownership data.
The parameters were explored on these same five frames. Unknown owners
are reported separately. Each .bits file uses one bit per source mesh,
least significant first, set if predicted hidden. Diagnostic only, never
load directly as a runtime .mvis. Verify dynamic sector activation, alpha,
sidedness and scene identity before any runtime use.

Guarded 2 m results in order NO, BE, BA return, BA waterfront, LA:
1160, 53, 238, 9, 286 queued zero-pixel meshes removed. No visible or
unknown removals in those frames. No timing or FPS prediction.
