# BA and LA focus probes

Use the parent tour build on a fresh directory, with the BA and LA maps from the same assets. Keep separate folders ending in /run. Copy the signed THUG2, CITY.map and the corresponding prefix-CITY.route renamed CITY.route into each one. The run prefix is for the opaque ownership probe, seven for the stage isolation probe and cars for the LA traffic experiment. Launch one folder at a time through the parent tour.sh wrapper inside the shared tools/ios queue. Do not mix the ID and flat shader runs in one process. Do not use this dataset for free roam.

Focus freezes retain the route masks. Frame readback, ID tagging, and counter logging are outside the measured intervals. The ID buffer reports the last opaque owner only. Zero-owner removal is a diagnostic upper-bound experiment. Never use these IDs as a general culling list. The timing plan is normal, zero-owner removal, 60 m, vehicle removal, then reverse, 12 draws of the scene per block after warmup. Earlier inventory logs omit the vehicle blocks. The traffic signatures use sublist length, first material checksum and pass. They identify observed vehicle meshes, not every possible vehicle. Simulation and shadows outside these sublists still run.

From repository root, let f point to this directory and d to the results directory containing run, seven/run, cars/run. For the archived pass inventory, use detail/run/LA.log. For the current binary, run/LA.log also has scene samples.

    python3 "$f/analyse.py" "$d"
    python3 "$f/models.py" "$d/detail/run/LA.log"
    python3 "$f/traffic.py" "$d"

The model scan looks for little-endian first material IDs in local mesh assets and reports ambiguous matches. Check actual draw counts in the traffic A/B before drawing conclusions. Median stage times include glFinish without game updates or screen presentation. The live route uses the regular frame timer.
