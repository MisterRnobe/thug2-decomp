# Route visibility benchmark for iPad 4

Diagnostic isolation I build, OpenGL ES, 2048×1536. Use a fresh staging directory. Run from the game repository root with the preconfigured iPad build, original data in out/macos-game-data/Data, the normal installed app and out/ipad4/launch. The iPad is reserved with the shared tools/ios queue. Run only on an idle, unlocked iPad with THUG2 closed. The wrapper saves and restores the installed executable. Never interrupt the wrapper during restore.

    t=tools/ipad4-render-bench/tour
    d=$(mktemp -d)
    ios=../ipad4-display/tools/ios
    maps="NO BO BE BA DJ LA AP AU CA PH SC SE SE2 ST TR"
    bash "$t/build.sh" "$d"
    "$ios" status
    "$ios" --task "THUG2 trace" ipad usb run /bin/bash "$t/tour.sh" "$d/prep" $maps
    python3 -B "$t/bake.py" "$d" $maps
    python3 "$t/routes.py" "$d"
    bash "$t/verify.sh" "$d" $maps
    "$ios" status
    "$ios" --task "THUG2 pairs" ipad usb run /bin/bash "$t/tour.sh" "$d/run" $maps
    python3 "$t/report.py" "$d/run"
    python3 "$t/view.py" "$d/run"

Use bash for word splitting of maps. On exit 75 wait for the other project then retry the same queue command. Each completed level has a log and will be skipped on retry. bake.py waits for each prep log so it can also run concurrently with trace. The prep trace logs camera positions and original mesh keys. Its frame times include tracing and are used only to select two expensive views for RGB checks per map. A reference image, repeat, optimized image and restored reference are captured without advancing simulation. Movement trials alternate which arm starts, one pair per location with a short warm-up. Both arms disable late world, particle drawing and discard. Keep simulation and the other renderer settings identical. The measurements include presentation.

TVR1 is a little-endian route-only format. Magic, zero-terminated level code (4 bytes), mesh count and row count are followed by ordered material/sphere keys, six-float AABBs and sorted rows of five signed integers (x,y,z,heading,division) plus a hidden bitset padded to whole uint32 words. Rows combine the guarded cubemap and face test with directional depth samples at observed subcells. The camera lookup tries 0.5 m, 1 m and 2 m rows then the parent mask. This sparse version uses the finest observed entry directly, unlike the gain thresholds of the original NO COM1 experiment. Uncovered positions keep AABB and NEON without a PVS mask. The route bypasses BVH and retains the original mesh visitation order. Unknown or moving meshes retain the fallback. No runtime packet cache. The map is loaded only with the explicit Freeze_Inventory_Atlas_ diagnostic route. Do not reuse the maps after changing scene assets.

A hit is a successful table lookup, not a proof of occlusion. The bake samples a finite number of camera poses. It cannot guarantee correctness of dynamic occluders, changes in material state or arbitrary viewpoints. Compare RGB and coverage before using performance data. The report excludes failed jumps, trajectories differing by over two metres at either endpoint, unbound optimizations and unexpected particle submissions. Check move_m for stationary starts. p95 uses presented frame intervals. The 55 FPS filter helps triage and is not a pass criterion.

For separate repeats after the initial sweep use the same maps and binary. The selection includes excluded pairs, under 55 FPS, RGB differences or missing RGB mask hits, gains over 20 FPS and regressions over 3 FPS. Four pairs alternate order per site. The repeats are selected for diagnosis and do not estimate the overall game average.

    maps=$(python3 "$t/retest.py" "$d")
    cp "$d/run/THUG2" "$d/retest/run/"
    "$ios" status
    "$ios" --task "THUG2 repeats" ipad usb run /bin/bash "$t/tour.sh" "$d/retest/run" $maps
    python3 "$t/report.py" "$d/retest/run"
    python3 "$t/repeat_stats.py" "$d"
    python3 "$t/view.py" "$d/run"

If a run was split, store the first raw log as run/CITY.first. Put the remaining pairs with two initial RGB checks in tail/run/CITY.route alongside CITY.log. report.py checks the suffix against the original route and uses only completed pairs from the first log. Never replace the original full route in run/.
