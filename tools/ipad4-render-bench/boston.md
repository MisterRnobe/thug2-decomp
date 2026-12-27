# Boston offline world experiment

From the repository root with the original BO data in out/macos-game-data/Data:

```sh
IPAD_GPU_SKIN=ON IPAD_RETINA_PROFILE=ON IPAD_RETINA_LIMIT_RANGE=ON IPAD_MIST_COMPARE=ON IPAD_BO_WORLD=ON tools/build-ipad4.sh --frame-profile BO
```

The diagnostic bundle in out/ipad4/bo-world contains BO.world. The host compiler
uses the original BO.scn.xbx and BO.tex.xbx. It converts eligible opaque strips to
triangles with per-face UVs and precombines texture layers in one 2048² atlas.
This intentionally trades away texture detail. There is no mesh decimation.
The game still loads the original level for visibility, scripts, physics,
nearby surfaces, dynamic objects, transparent passes and fallback.

On the test device place BO.world beside the executable. Optional BO.cfg in the
same folder holds two integers in metres, e.g. `15 0` for proxies beyond a 15 m
bounding sphere clearance with unlimited world range, or `15 60` (default).
The test alternates the same two views in reverse order. Mode 0 uses original
draws, mode 1 uses the proxy where possible. Both modes share the same residency.
Exclude Warm. Check Boston config, Boston world matches, Boston sample and actual
range_m in the engine log. Report from repository root with
`python3 tools/ipad4-render-bench/boston-report.py path/to/run.log`.

Host import smoke test with a dummy backend and one material, without visibility:

```sh
clang++ -std=c++20 -DIPAD_BO_WORLD -Isrc tools/ipad4-render-bench/boston-check.cpp src/render_mobile/geometry.cpp src/render_mobile/scene.cpp -o out/ipad4/bo-world/check
out/ipad4/bo-world/check out/ipad4/bo-world/Payload/THUG2.app/BO.world
```

## iPad 4 results

Two complete runs at 2048×1536 with 15 m clearance and unlimited range.
The first and second rows for each view are separate launches. FPS is
1000 / mean(pre_ms + draw_ms + swap_ms). Calls cover the full frame.
Thread time is the profiled thread, not GPU time.

| View | FPS original → baked | Thread ms | Calls |
| --- | --- | --- | --- |
| Street 1 | 29.63 → 29.40 | 23.95 → 20.15 | 668 → 401 |
| Street 2 | 33.68 → 38.98 | 23.62 → 18.58 | 669 → 401 |
| Hospital 1 | 53.28 → 54.98 | 15.20 → 13.78 | 335 → 235 |
| Hospital 2 | 59.98 → 58.99 | 14.34 → 12.90 | 336 → 236 |

Street replaced 532 visible meshes (9814 triangles) in three batches.
Hospital replaced 209 meshes (3509 triangles) in four. CPU savings reproduced.
Frame rate varied between launches. The early 60 m run did not activate
proxies due to the pass filter, and the rerun after fixing it was interrupted.
Both are excluded. The build was then left with the filtered-pass fix,
small-level loading guard and screenshot path fallback. Visual parity has
not been validated. Avoid using this preset for general gameplay.

## Distance LOD (BO.world v2)

Rebuild and deploy the binary and BO.world together. The optional third
BO.cfg field selects a geometry-only test. Use `15 0 1` or `15 60 1`.
Both arms use the atlas beyond the specified clearance, with full faces
in 0 and simplified faces in 1. Two fields still select original vs atlas.
Use the engine log's range_m after Warm. The touch label can show the
initial range even after the diagnostic changes it.

The compiler joins short edges per mesh, disallowing displacement beyond
8 inches or normal rotation over 45 degrees for surviving nondegenerate
triangles. Atlas coordinates and colours stay attached to surviving corners.
Unchanged or completely collapsed meshes use the original version.
The two ranges share one page for identical batching. The v2 records store
the full and optional reduced vertex counts as two uint16 values.
The 407 extra ranges cost 473544 bytes of vertex data. Across all records
the full path uses 29855 faces and the reduced path 24253. Only the subset
visible beyond the threshold affects the measured frame.

This is a diagnostic approximation. Small disconnected parts can disappear,
boundaries between meshes may separate, and texture details can shift.
Comparisons include moving traffic and periodic CPU profiling. Captures are
downsampled and do not establish pixel parity or show transitions in motion.

| Boston 2048×1536 | Distant faces full → LOD | FPS full → LOD |
| --- | --- | --- |
| Street unlimited 1 | 9814 → 8351 | 38.75 → 38.52 |
| Street unlimited 2 | 9814 → 8351 | 33.23 → 31.87 |
| Street unlimited 3 | 9814 → 8351 | 38.84 → 40.65 |
| Hospital unlimited 1 | 3509 → 3218 | 52.25 → 40.01 |
| Hospital unlimited 2 | 3509 → 3218 | 60.00 → 58.75 |
| Hospital unlimited 3 | 3509 → 3218 | 59.71 → 60.01 |
| Street 60 m | 2512 → 2140 | 59.89 → 59.98 |
| Hospital 60 m | 1148 → 1034 | 59.93 → 59.90 |

The unlimited Street runs saved 0.44–0.66 ms of thread time, with no
consistent FPS change. Hospital run 1 had 3.40 → 9.19 ms in swap. The
subsequent runs did not reproduce that drop. No GPU timer was available.
