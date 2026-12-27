# Boston frozen-frame comparison (F)

Build from the project root using
`IPAD_ISOLATE=F IPAD_GPU_SKIN=ON IPAD_RETINA_PROFILE=ON tools/build-ipad4.sh --frame-profile BO`.
Validate the resulting thug2-triple.log with
`python3 tools/ipad4-triple.py path/to/thug2-triple.log`.
F requires its own checker. The A–E validator expects 15 stops.

iPad 4, 2048×1536, unlimited world range, standard mobile geometry, no BO.world.
This run used the local game data without movies, streams or the RU overlay.
The player travels from the same two starts on three visits each. At phase 120
or the next drawable tick, freeze simulation. Record a warmed reference, check
nine 16×16 pixel windows against replay (RGB tolerance 4), then rotate order
across visits within each presentation group. Three warmup frames precede
each batch of 32. Presented batches come first. The replay uses the same
driver and GPU, including the cost of invoking the command list. Preparation
runs the ordinary render path with draw, state, uniform and attribute commands
suppressed and no swap. Resource creation and lifetime changes are not intended
to be emulated. Cold buffers or deletes invalidate the capture.

Times are equal-weight means of three batch times per frame. Thread CPU is
user plus system time of the calling thread. Elapsed includes a final glFinish
per batch with GL enabled. Without swap, that drain can be substantial.
These numbers are not individual GPU timestamps or whole-game frame rates.

| View | Path | No swap elapsed / CPU ms | Presented elapsed / CPU ms |
| --- | --- | --- | --- |
| Street | Preparation | 6.86 / 6.86 | — |
| Street | Recorded GL | 18.62 / 7.62 | 22.65 / 9.56 |
| Street | Normal | 19.90 / 15.02 | 21.75 / 18.60 |
| Hospital | Preparation | 4.98 / 4.87 | — |
| Hospital | Recorded GL | 14.43 / 3.43 | 18.42 / 5.89 |
| Hospital | Normal | 16.17 / 8.95 | 17.41 / 11.98 |

All six snapshots matched sampled pixels. Each path processed the same draw
count within a stop (621–626 street, 308–318 hospital). Replay saved CPU time.
It improved no-swap elapsed time, but gave no presented-frame improvement.
The runs do not separate driver, GPU and presentation waits.
