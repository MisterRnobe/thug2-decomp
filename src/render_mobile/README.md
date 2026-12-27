# Mobile renderer

The iPad build links two targets. `thug2_mobile_core` needs C++20 only. `thug2_mobile_gles` contains the iOS OpenGL ES 2 backend, the bridge to game resources and the compatibility GPU.

## Frame flow

1. The game selects the view, target and scene passes. `level.cpp` uses the visibility index to select candidates for the opaque and late passes. The mobile queue filters visibility, splits near and distant opaque draws and sorts flagged transparent surfaces by depth. Shadow receivers retain source order.
2. `gles/world_adapter.cpp` checks material and geometry eligibility. It translates CPU buffer mirrors and the current view into portable inputs. Texture handles must remain valid through `finish()`.
3. `geometry.cpp` compiles static strips into indexed triangles, drops degenerate joins and packs XYZ, BGRA and UV into 24-byte vertices. Pages hold up to 65,535 vertices. A change to the vertex source, index source or layout invalidates the cached range.
4. `scene.cpp` combines adjacent ranges with equal material on one page. Flush batches before a compatibility draw, a view change or a target change. Reset the caches on scene unload or device reset.
5. On first use of a world scene, before the first visibility query, the render thread prepares both opaque and transparent geometry. Then `gles/world_backend.cpp` uploads the populated portion of each static vertex page and restores the previous array buffer binding. Without a current GL context, the first draw uploads the page. A mesh changed after this point goes through the direct draw path. Explicit level list rebuilds may append new ranges. Visibility and the index list still depend on the camera. The backend manages VBOs, shaders, opaque surfaces without alpha discard, and projected shadows. Eligible moving objects use direct strips. `skin.h` transforms positions with up to three bone influences per vertex. Single-layer poses use 24-byte vertices. Multi-layer poses retain all four UV sets. The adapter applies animated vertex colours to a temporary stream without modifying the source buffer. `gles/layers.cpp` handles supported multi-texture and animated UV materials. Rigid reflection passes use a camera-space reflection vector from the position and normal.
6. The sky keeps its own visibility and pass order. Its eligible meshes use direct strips with depth testing enabled and depth writes disabled.
7. Bitmap text and sprites enter `gles::draw_hud` with their own textures and quad indices. A dedicated screen-space program shares the GLES state cache and triangle batch. The glyph and sprite corner orders differ. Keep the supplied indices and flush before changing states or targets.
8. Unsupported material combinations, skinned reflection passes, LOD chains and unsupported particle blend modes still use the compatibility GPU. Both paths share textures and the render target. Invalidate cached GPU state when crossing between them.
9. `gles/particles.cpp` can draw transparent sprites into a smaller layer and composite it over the scene. Half and quarter refer to each dimension of the particle layer. The scene resolution and sprite count stay unchanged. Limited mode shrinks nearby oversized quads.
10. `gles/trails.h` handles billboards, ribbons, lines and triangle streams. Particle systems hand off the unlocked vertex range directly. The shared index pattern uses two triangles per quad and accepts up to 16,384 quads in a 16-bit stream.
11. `gles/effects.h` handles loading images, the progress bar, the scene copy, history blend, brightness cutoff, four-tap blur and bloom composite. The blur reads four source texels in one draw per axis. The first tap replaces the previous colour and later taps add with source alpha. The single write can round differently from four successive writes.
12. `gles/targets.cpp` finishes pending layers and batches before changing attachments. Each offscreen colour image owns a framebuffer. Depth storage belongs to the selected depth surface and can be shared by both history images. Colour-only passes detach depth. Changing particle resolution can replace the depth attachment without reallocating colour history.

The engine still schedules passes, selects materials and supplies state and resources through the existing GPU interfaces. When two layers share an image with different address modes, the sampler repeats and the clamped layer limits its coordinates to the outer texel centres.

## Repeatable iPad run

Use `tools/build-ipad4.sh --barcelona` for a city benchmark with the normal compatibility fallback, 640×480 scene, 60 m range and limited particles. The skater starts on the board at 15 locations, accelerates and jumps using virtual controller input. Each section lasts 540 simulation ticks. The first 60 ticks after each cut are excluded. Touching a control cancels the run. After the last section the game returns control and writes the buffered frame measurements to `thug2-engine.log`.

Run `python3 tools/ipad4-trace.py thug2-engine.log` on a complete log. Overall FPS divides the total presented frames by their combined wall time. Moving FPS includes only horizontal speeds from 0.3 to 45 m/s to exclude stops and restart jumps. The reported distance is an estimate from sampled horizontal positions. Use the same scene resolution, range and particle mode for comparisons. The main thread timing is CPU time. Draw and swap include stalls and do not measure GPU execution directly.

The city log reports `preload` transfers and elapsed CPU-side submission time at scene preparation. This measures the GL submission step only. It excludes CPU geometry compilation and does not wait for GPU completion. During play, `uploads` and `uploadVertices` count static buffer transfers and vertices, `compiled` counts newly packed meshes, and `deferred` counts submissions redirected from preloaded pages to the per-object path. Compare the first and second lap separately. GL call reports only include calls lasting at least 1 ms.

The city run also records wall and main-thread CPU time at seven boundaries without forcing GPU completion. Each `phase` line precedes the corresponding `jump` frame. The stages cover the interval from the previous swap to draw_world, scene submission until particles, particles, the remaining scene work, postprocessing, HUD and present setup, and SDL_GL_SwapWindow itself. The script prints stage means for all measured frames and frames over 100 ms. Mach thread counters can advance in bursts across stage boundaries. Per-stage residuals can be negative and cannot isolate driver waits or GPU duration. Compare elapsed times by stage and use aggregate CPU time over the full route. The older pre/draw/swap split uses the first recorded draw and includes setup in swap, so the boundaries differ.

Use `tools/build-ipad4.sh --barcelona-waits` to sample the main thread's Mach run state from a worker. It requests a 2 ms sleep between samples. Each poll is assigned to a stage by its monotonic timestamp after the worker stops. The sampler labels selected OpenGL calls, marks changes during a poll as transition, and treats polls taking over 0.5 ms as uncertain. The swap stage already isolates SDL_GL_SwapWindow. The other label includes uninstrumented calls. Waiting percentages count samples, not milliseconds. A running/runnable sample does not prove that the thread is on a core. A wait observed during a GL call can relate to earlier GPU work. When Mach returns a single state throughout a run, the analyzer suppresses attribution because the samples may be biased.

Use `tools/build-ipad4.sh --barcelona-waits-ab` to check the observer effect over two laps. Each section runs once with the sampler and once without it. Both variants retain the same GL labels and rendering path. Both also record elapsed time for selected GL calls lasting at least 1 ms in `longgl` lines. Each call is assigned by its end timestamp. The reported mean per frame includes frames with no long calls and excludes shorter calls. This measurement includes time when the thread was preempted. Start and stop costs fall in the excluded warm-up. Compare within the same launch and inspect the wait sample count before drawing conclusions.

Use `tools/build-ipad4.sh --barcelona-ab` for two consecutive laps in one launch. The renderer alternates the baseline and optimized submission paths on successive legs. With 15 legs the second lap gives each location the opposite path. Both paths use the same scene resolution, range, particle mode and compatibility settings. Only this comparison build enables the experimental path. It reuses world shader parameters and discards scene depth after the last viewport. Wait for the buffered frames after all 30 legs. The same trace script reports FPS and p95 for each path and the paired change in frame time for every leg. Compare the two paths within a run because device speed can vary between launches.

The iPad draws touch controls on the drawable before presenting, at display resolution independent of scene scale. UIKit handles hit testing and supplies button artwork at setup. The status strip refreshes on changes and the FPS timer. Two premultiplied RGBA textures share the HUD shader. The plain Barcelona diagnostic saves a framebuffer during its first warm-up.

Use `tools/build-ipad4.sh --barcelona-overlay` to alternate UIKit controls and hidden controls, or `--barcelona-overlay-gl` to alternate UIKit and GLES controls. Both tests keep the same virtual gamepad, camera route, render settings and automatic input. The first second after each cut is excluded. On the second lap each location gets the opposite mode. UIKit visibility changes are recorded on the main queue. The GLES comparison also saves a downsampled framebuffer in the app's temporary directory during warm-up on the second leg.

The shared GLES state cache follows the single iPad context across passes. Invalidate it on external rendering, resource deletion, context changes and after presenting. The per-program uniform cache in layers.cpp is owned by the linked layer program. For consecutive client-array draws, `ClientLayout` reuses pointer definitions when the base address, stride and offsets match. Each draw still reads the current vertex data. A new run or a transition to a VBO invalidates this layout. Layer UV and reflection pointers are set individually because their sources may change.

Use `tools/build-ipad4.sh --barcelona-cache` to alternate original and cached GLES state submission. The glcache counts cover the measured portion of each leg and include the tracked state and layer uniform setters. They exclude vertex pointers, transform uploads and draw calls. The two Guell captures use different filenames. Camera smoothing and particles can differ between laps.

### Comparing layered materials across maps

Run `tools/build-ipad4-layers.sh` to build Boston (BO), Berlin (BE) and Barcelona (BA), or `tools/build-ipad4.sh --layers BO` for one map. The suite keeps each binary and IPA in `out/ipad4/layers-<code>` and `out/ipad4/layers-<code>.ipa`. As with the other iPad builds, game data stays on the device. Launch each build separately and save its complete `thug2-engine.log` before the next launch truncates it. Leave the touch controls alone during the run.

Every map has 15 starting points. Boston and Berlin use level restart positions and headings. Barcelona uses the original city itinerary. After five seconds of free skate, each leg has one second of warm-up and three measured seconds. The odd leg count reverses the order on the second lap. Both modes use the shared GL cache. The baseline restores state after every layered draw and sets all client pointers. The optimized path keeps bindings across adjacent draws, releases excess units and attributes on a transition to fewer layers, and skips texture selection only when the image is clean and its binding and wrap modes match. The direct and layered paths each cache their own client layout. End the layer run before switching to a different backend, fallback draw or render target.

Run `python3 tools/ipad4-trace.py out/ipad4/layers-{BO,BE,BA}.log` for per-map and pooled comparisons. FPS is total frames divided by timed seconds. The final median uses one delta per matched location. The `gllayers` counters include actual program binds, texture binds, active texture changes, attribute enable/disable calls and pointer updates inside layered draws and their cleanup. They do not measure GPU duration. With OS logs, run `python3 tools/ipad4-os-report.py out/ipad4/layers-BO-os.txt out/ipad4/layers-BO.log` separately for each map.

### First use of shaders and textures

`tools/build-ipad4-shaders.sh` builds two diagnostics for each of BE, BO and BA. To build just one, use `tools/build-ipad4.sh --shaders BE` (on demand) or `tools/build-ipad4.sh --warm-shaders BE` (preload). Both laps use the ordinary state cache, with no layer experiment, screenshots or explicit GL waits. Run each build in a fresh process. The first lap is the first visit in this process. Driver caches may persist across launches.

Preload runs on the render thread when preparing a world scene. It visits distinct supported layered materials and issues one zero-area triangle per new shader key with real textures. This can move texture decoding and uploading into startup as well. The `shader_preload` line reports wall time inside the preload function. It does not measure the change in overall launch time.

Save the game logs under the binary names with a `.log` extension. Run `python3 tools/ipad4-trace.py out/ipad4/{shader,warm}-{BE,BO,BA}.log`. The table gives measured FPS and p95 for each lap, plus peak frame duration including camera cuts. The first 60 ticks after each cut are excluded from FPS. Frames at least 75 ms long are listed individually. The OS report accepts these logs as well. Its baseline and revisit rows correspond to consecutive laps with identical settings.

The tracer measures CPU-side elapsed time inside selected GL calls, including any driver stalls. It times compile and link with their status queries, tracks the first draw per linked program, and counts subsequent draws separately. Uploads cover texture and buffer GL calls, excluding CPU decoding. State covers texture and buffer binds and vertex attribute pointers. These are partial timings and the probes themselves add overhead. Compare runs with the same instrumentation. Per-frame data starts at the first positive simulation tick. Earlier events can appear at tick zero.

### Direct strip experiments

Use `tools/build-ipad4.sh --batch BA` (also BO and BE) to compare direct strips with and without merging. The older `--barcelona-batch` alias selects BA. Two laps cover 15 locations, alternating modes every four seconds and reversing the assignment on lap two. The first second after each cut is excluded. Adjacent strips may share a draw if their resolved materials and layouts agree. Layered draws also require matching layer transforms, shader, camera, viewport and target orientation. Temporary vertex data is copied and degenerate indices preserve winding. The existing page-based world batching runs in both modes.

Save each log after all 30 legs. Run `python3 tools/ipad4-trace.py out/ipad4/merge-{BA,BO,BE}.log` for the paired report. The engine's direct counter counts logical strips before merging. The per-leg `glbatch` counters record eligible strips, saved draws, the layered subset, copied vertex bytes (excluding indices) and GL errors. The report estimates issued calls by subtracting the measured merge rate from the logical count. Capture files `thug2-single.ppm` and `thug2-batch.ppm` are written during warm-up at the first location of each lap. Each launch overwrites the pair. Regular builds omit the experiment.

### Default iPad geometry path

Ordinary iPad builds and `--barcelona` enable static layered strip batching
and persistent GLES vertex and index buffers. The renderer keeps the client
arrays for fallback if the upload fails. The combination adds level-load
work and memory, both excluded from timed frames. Use
`IPAD_LEVEL_BUFFERS=OFF tools/build-ipad4.sh --barcelona` to run the old
path. Omit `--barcelona` for the menu. The next invocation without the
environment override restores the default. Separate comparison modes keep
their own baseline settings.

### Static strip experiment

Build with `tools/build-ipad4.sh --static-batch BA` (also BO and BE). This uses the same paired route and screenshots as the dynamic strip test. The baseline uses normal rendering with both strip experiments disabled. Both laps share the same allocation at level load, so frame timings exclude preprocessing. Analyze the logs with `python3 tools/ipad4-trace.py out/ipad4/static-{BA,BO,BE}.log`. Mixing static and dynamic logs in a single paired suite is rejected.

The additional pages hold adjacent layered level geometry in GLES client memory. The renderer copies vertices and rebases indices once when building the level. It joins draw ranges only when consecutive visible meshes agree on the resolved layers, camera and vertex layout. A gap in visibility, a changed source revision or a reordered strip ends the range. Animated vertex streams and skinned geometry retain their usual draw path. This avoids application-side per-frame vertex copies for merging. GLES may still upload client arrays internally.

The `static` line reports prepared strip count and source payload bytes before the route. Storage excludes connectors, table entries and allocator overhead. The `glbatch` counters report the actual merges during each timed segment. A zero vertex byte count is expected in the static run.

### Static VBO and index buffer comparison

Build `tools/build-ipad4.sh --resident BA` and repeat for BO and BE. The static strip selection, merging and draw order are the same in both variants. Each pass packs its eligible pages into one pair of GLES buffers at level build. The baseline uses the matching client arrays. The resident variant uses byte offsets into the buffers, with page-local 16-bit indices. The test retains both copies for switching variants and fallback. Timed frames exclude the initial uploads.

Run `python3 tools/ipad4-trace.py out/ipad4/resident-{BA,BO,BE}.log`. The `resident` line reports cumulative bytes uploaded and errors. Each `glresident` line records issued static draws using GPU buffers, client arrays or an unexpected fallback. The report checks all 30 intervals per map. In this experiment `thug2-single.ppm` captures the client-array baseline with static merging enabled and `thug2-batch.ppm` captures the VBO/IBO path. The experiment is excluded from normal builds.

### Combined static batching and GPU buffers

For each of BA, BO and BE, build `tools/build-ipad4.sh --combined-forward BA` and
`tools/build-ipad4.sh --combined-reverse BA`, substituting the map code. Keep the
two builds separate. Run each once and save the complete 30-leg log. Both use
the same static pages and GPU allocation. The baseline bypasses those pages
and the combined variant uses static ranges in the GPU buffers. Initial uploads
and the extra memory needed for the A/B setup are outside the timed comparison.

Run `python3 tools/ipad4-trace.py out/ipad4/p1-{BA,BO,BE}-{forward,reverse}.log`.
The parser verifies buffer usage and pairing. It rejects repeated orders for a
map. With both orders available for every map, the report also pools timings by
location and counts locations where the combined path won in both runs. The
path sensitivity check keeps individual pairs whose horizontal RMS separation
is at most one metre across at least 90 common simulation ticks, so it can
exclude different lines through a level without changing the primary result.

Run `clang++ -std=c++20 -Isrc -fsanitize=address,undefined tools/tests/ipad4-strip-batch.cpp -o out/ipad4/strip-test && out/ipad4/strip-test` from the repository root after creating the iPad build directory. This checks triangle order and winding, source buffer lifetime, material and layout boundaries and 16-bit index capacity.

The OS report also shows paired results for locations with mean system CPU usage at or below 85% in both modes. This is a sensitivity check for launch-time load. Use the complete route for the primary comparison because rendering itself contributes to CPU usage.

Use `tools/build-ipad4.sh --barcelona-stream` for two shorter laps with the shared cache enabled in both modes. This diagnostic compares skinned client arrays with three rotating sets of reusable VBOs. Each leg has four timed seconds. The glstream counters also estimate an upper bound for merging adjacent direct objects with matching transforms, vertex layouts and materials. The count ignores intervening non-object passes. The upload timing includes binding and any required buffer growth.

Use `tools/build-ipad4.sh --barcelona-noop` to measure the main loop with and without GLES submission. Each of the 15 sections runs once per mode over two laps. The first 30 ticks after every cut allow real resource setup. The next 30 are also excluded from the timed samples. In no-op mode the last frame stays on screen. Simulation, culling, CPU geometry, particle preparation, HUD and control vertices still run. The diagnostic consumes prepared draw arguments and suppresses per-frame GLES commands and SDL swap. Initialization, resource lifetime and exceptional queries can still reach the driver. The cold counter includes deferred image requests, possibly repeated for the same texture. It is not a GPU command count.

Use `tools/ipad4-trace.py` for arithmetic on the game trace and `tools/ipad4-os-report.py` to verify device utilization. No-op FPS is the rate of completed loops under the normal 60 Hz clock. The pacing scope includes both sleep and yield. Subtract it from elapsed frame time only, since the thread CPU clock already excludes sleep. Simulation costs per tick and render costs per drawn frame have different denominators. Differences between runs include driver work, scheduling, cache effects and contention. They do not measure isolated GPU execution time.

Use `tools/build-ipad4.sh --barcelona-stages` for six laps of the same 15 sections, with one second of warm-up and four measured seconds per section. Allow 500 seconds for the system profiler. Each location rotates through all modes. Black or stationary output is expected during this diagnostic.

| Mode | Work submitted |
| --- | --- |
| baseline | Normal GLES frame and presentation |
| nodraw | Suppress draw calls only, retaining clears, state changes, uploads and presentation |
| tiny | Force every viewport to 1×1, retaining full-size render targets, clears and presentation |
| finish | Finish all pending work before presentation |
| offscreen | Finish on the same drawable and skip presentation |
| noop | Suppress frame submission and presentation as in the two-lap diagnostic |

The game log records one glprobe line per section. Check the mode counters and errors with `tools/ipad4-trace.py`. The Finish column includes 0.5 seconds of active warm-up per section. Compare finish with offscreen to estimate presentation overhead under forced synchronization. The regular renderer can overlap CPU and GPU execution. The tiny viewport also changes tiling and primitive coverage. The mode differences are not independent costs to add together.

For system counters on a jailbroken iPad 4, run `tools/build-ipad4-os.sh` and copy `out/ipad4/thug2-os` to the device. Start `./thug2-os 320 /path/to/app-container/tmp/thug2-engine.log > os.txt` shortly before launching a two-lap diagnostic. Append the current PID of backboardd after the engine log path to record its CPU time. The Board% column uses one core as 100%. The process can also service unrelated system work. Use the actual path of the log, which the game truncates at launch. Copy both files back from the same run and run `python3 tools/ipad4-os-report.py os.txt thug2-engine.log` on the host.

The profiler reads the SGXDriver554 service and Mach host CPU totals. CPU is the busy fraction across both cores. Device, renderer and tiler percentages include system work and can overlap. Pressure is a raw notification value, without a temperature scale. Treat hardwareWaitTime as an opaque counter. The sampler sleeps 250 ms between reads. The report matches changes in log size to camera cuts and only counts whole polling intervals inside each measured section. Use it for trends across sections. Poll delays, driver averaging and scheduling jitter limit timing precision. Check coverage warnings and use the game trace for individual calls.

Use `tools/build-ipad4.sh --gpu-profile` for the native-only route followed by a fixed-camera GPU comparison. The run measures the normal scene with particle discard, zero-color particle masking, bloom disabled, a scene at 5/8 resolution, particles disabled and a serialized frame, then repeats in reverse order. Each pass warms up for 8 frames and measures 36. The regular scene and quarter-resolution particles return after the comparison. Look for twelve `route gpu` lines before comparing averages with `tools/ipad4-trace.py`.

Only the serialized pass calls `glFinish`. The three wait columns give the time the CPU blocked at the end of the scene, postprocessing and HUD. The post and HUD intervals include command submission and the corresponding wait. Serialization changes GPU scheduling and tile stores. Use the normal runs to compare overall frame time.

Build with `tools/build-ipad4.sh --diagnostic` for the Barcelona fountain or pass a level and a spot, e.g. `tools/build-ipad4.sh --diagnostic BA 1991.9,10.9,-1711.3,-178.6`. Run without touching the screen. Manual control cancels the sequence. A normal `tools/build-ipad4.sh` build starts at the menu and omits the trace.

Use `tools/build-ipad4.sh --native-only` with the same optional level and spot to test without compatibility shaders. The Native button stays locked. Unsupported draws are counted and skipped, so check the picture as well as the log. This mode still uses engine resources, transforms and render states. The ES 2 backend lacks sample-count queries for sun flares, so iPad builds skip those requests.

Run `python3 tools/ipad4-trace.py --require-native thug2-engine.log` on a full native-only log including startup. The check requires a complete route, a populated mobile queue and zero compatibility draws. The `queued` counter counts mesh entries across scene passes, `passes` counts those passes and `blocked` counts refused draws. The cumulative total includes loading and is logged every 120 frames and on any refusal.

The diagnostic starts with quarter-resolution particles. It jumps three times, runs and skates away, then returns to the start. Movement uses simulation ticks. The log has one sample per presented frame. At a fixed camera it tests five particle modes twice in reverse order, with 10 warm-up frames and 60 timed frames per pass. The first warm-up for each mode writes a downsampled game frame to the app's temporary directory as `thug2-<mode>.ppm`.

Copy `tmp/thug2-engine.log` from the app container and run `python3 tools/ipad4-trace.py thug2-engine.log` with Python 3.10 or later. Compare runs at matching camera, resolution and draw distance. Frame times include update, draw and swap. Driver stalls can appear in any of these intervals. They do not measure GPU execution in isolation.

The `mesh` counter tracks calls through the compatibility mesh renderer. `skin` and `vertices` count its remaining skinned meshes and vertices. `directSkin` is a subset of `direct`. `glyphs` and `hudSprites` count quads submitted to the HUD shader. `particleQuads` and `fallbackQuads` track native and compatibility sprite counts. `trails` counts direct stream draws. `effects` counts native postprocessing draws. `switches` counts logical colour surface changes and `allocations` counts scene and intermediate attachment storage definitions, excluding the separate particle layer. The historical `half` column counts sprites drawn into either reduced layer. The Mobile / Classic button switches renderers at a frame boundary.

## Portable checks

From the repository root in bash or zsh on Apple Silicon, run

```sh
mkdir -p out/ipad4
set -e
for test in mobile_scene mobile_queue mobile_skin mobile_objects mobile_client_layout ipad_particles ipad_triangle_batch ipad_range; do
  xcrun clang++ -std=c++20 -ffp-contract=off -Isrc -fsanitize=address,undefined src/tests/${test}_check.cpp src/render_mobile/{geometry,scene,visibility}.cpp -o out/ipad4/check-$test
  out/ipad4/check-$test
  echo "$test passed"
done
```

## Algorithm audit on iPad 4

Build each map separately with `tools/build-ipad4.sh --audit BA`
(also BO and BE). Save a separate complete `thug2-engine.log` after
each lap and run `python3 tools/ipad4-audit.py out/ipad4/audit-{BA,BO,BE}.log`.
The 15 timed sections per map exclude the first second after each cut.
Simulation counters use ticks and rendering counters use presentations.
Use a separate `--world-light` run for timings. The additional audit work
changes frame time and warms caches.

The probe counts original world meshes, BVH candidates and out-of-tree
meshes rescued by the changed-bounds check. Every fourth frame, it replays
the emitted indices twice. Both scans materialize a source-ordered list.
One marks bytes and checks the bounds of rejected meshes. The other
enumerates set bits assuming static bounds. The probe alternates their
order separately for opaque and late passes. Neither list drives rendering.
Mismatches mark a case where the static assumption fails. Zero mismatches
on a route cannot establish correctness for all scripts and levels.

Strip counters narrow adjacent draws by first texture, all resolved
layers, vertex layout and camera. The last count is an upper bound on
potential merges within these runs. It ignores buffer capacity and copy
cost. The cache counter for collision queries means a cache was supplied.
The query can still fall back to the grid when outside its bounds.

## World rendering profile on iPad 4

Use `tools/build-ipad4.sh --world-profile BA` or `--world-light BA`.
BO and BE select Boston and Berlin. Capture the complete log from
each one-lap launch and run `python3 tools/ipad4-world.py path/to/logs/*.log`
separately for each mode, with one log per map. Run the existing
`tools/ipad4-os-report.py` with the matching system trace and game log
for device utilization. Both builds keep the same renderer settings.

Every fourth presentation measures exclusive wall time from the world
boundary to particles using the Mach clock. Nested scopes charge only the
innermost stage. Samples stay in memory until the lap ends. Unsampled
frames skip the clock reads but still run the scope guards. Compare
neighboring frame times to estimate instrumentation overhead. Scene
changes, tick scheduling and system activity can also affect this estimate.

The light mode times indexed draws, skinning, visibility tree traversal,
mesh filtering and queue ordering. Other includes all remaining work.
The detailed mode adds material resolution, object and world geometry
submission, state setup, image binding, uploads and compatibility draws.
The state and layer scopes include CPU work around GLES commands. Draw
times include any driver stalls. Neither mode inserts GPU barriers or
measures GPU execution duration. The first second after each cut is excluded.

## Object submission on iPad 4

The GLES adapter caches successful index checks on each index buffer.
Only strips starting at zero may reuse a check. A write lock changes the
revision. Longer strips and smaller vertex limits require validation again.
The NEON skinning path transforms all four components together. If any
influence produces W other than one, the scalar path recomputes the mesh.

Use `tools/build-ipad4.sh --objects BA` (or BO, BE) for two laps alternating
the original and optimized paths. The second lap reverses the assignment
at every location. Save a separate complete log per map and pass them
together to `python3 tools/ipad4-trace.py`. The report pools frame times
and shows paired location deltas. Both changes are tested together.

Run `tools/build-ipad4-objects-test.sh` to build the standalone device test
at `out/ipad4/objects-test-armv7`. It checks index cache invalidation and
compares both vertex layouts byte for byte with the scalar implementation.

## iPad 4 texture diagnostics

The iPad build uses NEON for complete 4×4 DXT1, DXT3 and DXT5 blocks.
Other layouts use the engine decoder. Set `IPAD_DXT_NEON=OFF` in the
CMake cache to disable this in normal builds.

Run `tools/build-ipad4.sh --textures BE neon` from the repository root.
Choose BE, BO or BA for Berlin, Boston or Barcelona. Each diagnostic
build forces its own decoder. Use `scalar` for the engine reference,
`neon` for on-demand decoding or `preload` for early static texture
uploads with NEON. Save the game log after each complete lap and run
`python3 tools/ipad4-textures.py path/to/logs/*.log` with one log per
map and mode. Compare the same maps across all modes.

Route totals include camera cuts. Timed sections omit the first second
after each cut. Upload times measure CPU time inside the GL call and
include any driver stalls. They do not measure GPU execution.

Build the standalone ARMv7 comparison with `tools/build-ipad4-dxt-test.sh`.
Run `out/ipad4/dxt-test-armv7` on the device with optional paths to
`.tex.xbx` dictionaries to compare level-zero RGBA bytes as well as
synthetic blocks.

## Another API or platform

Implement `mobile::Backend` from `geometry.h`, provide a resource adapter and supply view matrices, viewport and target orientation. Android needs a window/context bridge in place of SDL UIKit drawable properties. Metal needs its own buffer, pipeline and command encoder implementation. The strip compiler, skinning, visibility index and batching logic are portable.

## Sparse world visibility

The iPad renderer enumerates BVH candidates in source order using 32-bit
words. Each level pass registers all occurrences of its mesh pointers.
Call `mobile::bounds_changed(mesh)` when mutating a mesh sphere. The pass
keeps those indices until it rebuilds. A mover outside a visited leaf
still goes through the original bounds check and visibility filters.
Changing list membership or order rebuilds the index.

Build with `tools/build-ipad4.sh --visibility BA` (also BO and BE).
The second lap reverses the selection of baseline and optimized modes.
Warm-up checks in optimized legs count missed changed bounds and fall
back to the full pass on a mismatch. Check the final `visibility checks`
line and run `python3 tools/ipad4-trace.py out/ipad4/vis-{BA,BO,BE}.log`.
