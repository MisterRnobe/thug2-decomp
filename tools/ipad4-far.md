# Boston G — far static mesh groups

Build at the project root with the original BO files:

```sh
IPAD_ISOLATE=G IPAD_GPU_SKIN=ON IPAD_RETINA_PROFILE=ON tools/build-ipad4.sh --frame-profile BO
p=out/ipad4/isolation/BO/G
python3 tools/ipad4-far.py "$p/run.log" "$p/groups.csv"
```

The diagnostic bundle must include BO.far. Like F, it writes thug2-triple.log
in the temporary folder on the device. Copy that to run.log before reporting.
Use the same build's groups.csv. The report also writes run.csv containing the
sector, material, draw-list slot and original triangle count for each far mesh.

At build time far-mesh.cpp reads bounds, sector IDs, triangle strips and
material properties from BO.scn.xbx. far.py resolves sector names from the
BO QB symbol tables and assigns ordered name-based categories. They are
heuristics. A sector may contain different kinds of geometry. A matching
material plus bounding sphere identifies a mesh at the snapshot. If only
bounds match, all candidates must agree on category. Duplicate keys can
represent multiple instances, so a recorded sector name can be representative.

In each frozen scene one untimed scan takes the opaque and late world meshes
that passed visibility and whose bounding spheres lie entirely beyond 60 m.
Timed draws skip the selected slots before per-mesh visibility. Near meshes,
traffic, particles and other passes stay enabled. The last test uses the
engine's actual 60 m range including spatial rejection, instances and effects.
It is intentionally outside the two full-range control samples. The number
of omitted meshes in range60 is not instrumented. The all_far row includes
all groups. The buildings row includes office, library, church, statehouse
and other_buildings. Do not sum time deltas.

Each of the six visits freezes a different simulation tick. Each group uses
three warmups and 24 displayed frames including one final GPU drain per batch.
Order rotates across visits. Elapsed times include presentation. CPU measures
the render thread. A draw count check compares full controls before and after
the masks. Positive saved_ms means faster than their mean. The unmapped group
is a placebo when it contains zero meshes. Small differences near its noise
level should not drive rendering changes. No GPU timer or simulation ticks
are included in the measurements.

## Results (iPad 4, 2048×1536)

The test used the original Boston static path without the experimental atlas,
LOD, movie, streaming audio or localization packs. It holds simulation still.
In the three Street snapshots 680 visible far meshes on average had matches.
Buildings accounted for 277 and removing them took the render path from
20.65 to 17.88 ms, saving 2.95 ms of thread time and 161 calls. Removing all
far world meshes took it to 17.26 ms, versus 16.94 for the real range switch.
Disabling offices, the library or the church individually did not show a
repeatable elapsed-time benefit. On Hospital the building group alone saved
1.14 ms of thread time with no consistent frame-time gain.

These are removal experiments. They do not predict the cost of replacement
models. The range switch affects more paths and is always measured last.
