# iPad 4 renderer CPU benchmark

Run `tools/ipad4-render-bench/build.sh` on the Mac with the same Xcode and
GSL checkout as the iPad port. Copy `out/ipad4/bench/render-bench` to a
fresh executable path on the device. Run as mobile from the game's
`Data/levels` directory. No app installation or writes to game data.
For a local Apple Silicon correctness check use `build.sh --host` and
the resulting `out/ipad4/bench/host` from the equivalent directory.

Save stdout, concatenate repeats and run
`python3 tools/ipad4-render-bench/report.py FILE`.
Each of the 45 views alternates the order of nine timed blocks per pair,
after warmup. The report takes the median across repeats per view, then
the median across views. Delta is computed within each pair first.

The scene reader, visibility tree and StripBatch come from the project.
The camera is an approximation at each diagnostic starting position,
with a horizontal 90 degree view and 60 m range. File order, first index
buffer and static geometry only. There is no runtime pass selection,
occlusion, animation, GPU submission, driver or display timing.

- commands compares rebuilding a model of first-pass state against copying
  cached records. The cache uses 48 bytes per mesh. No invalidation cost.
- batch compares emitting mesh views against joining adjacent compatible
  strips in scratch storage. Groups are precomputed. Saved draws are
  potential reductions in this model, with no credit for driver savings.
- layout compares pointer traversal and indexed contiguous bounds.
- neon compares scalar and NEON distance checks on already packed bounds.
- gather includes packing a fresh selection before the NEON test.

The last three experiments overlap. Do not sum deltas or convert to FPS.

From the project root, run `tools/ipad4-render-bench/build.sh --host` and
`out/ipad4/bench/host --pages out/macos-game-data/Data/levels/*/*.scn.xbx`
to check staging memory reclamation. This mode mirrors incremental uploads
in RAM and compares vertex bytes and indices with a retained page after
every 97 accepted meshes and at page boundaries. It uses first-buffer
single-pass candidates in file order. Rejected geometry is reported on stderr.
The byte count covers vertex payload only. No GL calls or device access.
