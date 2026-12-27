# Boston H — flat-colour boxes beyond 60 m

From the repository root with original game data and the iPad toolchain:

```sh
IPAD_ISOLATE=H IPAD_GPU_SKIN=ON IPAD_RETINA_PROFILE=ON tools/build-ipad4.sh --frame-profile BO
p=out/ipad4/isolation/BO/H
python3 tools/ipad4-box.py "$p/run.log"
```

H uses a separate BO.far layout. Deploy it with the matching executable.
Collect thug2-triple.log from the app temporary directory as run.log.
The first two visits also write /var/tmp/thug2-box-0.ppm through -5.ppm
on the test iPad. Each triplet is full, boxes, hidden. The captures use
every second pixel after timing. The frozen HUD carries pre-test FPS.

Use the same offline name groups and far-sphere rule as G. The build stores
the source sector and six bounds coordinates per mesh. Before timing, merge
only visible building pieces beyond 60 metres within each sector. One box
per sector, 8 corners and 12 triangles each, minimum thickness 1 inch.
Draw them in a single depth-tested indexed draw with a constant colour.
The shape can fill holes, cross into nearer space and hide other geometry.

Three visits per view. Simulation is frozen for each comparison. Rotate
original, boxes, hidden and repeat in reverse. Each batch uses four warmup
frames, then 32 frames with presentation and one final GPU drain.
The report checks equal skipped mesh counts in both alternatives, unchanged
original draw counts, one extra draw per boxed frame versus hidden, and
complete snapshots without GL errors. Compare within each visit. Thread CPU
and elapsed time overlap. The results omit simulation and box generation.

## Results — iPad 4, 2048×1536

| Visit group | Mode | Calls | Wall ms | CPU ms | FPS equivalent |
| --- | --- | ---: | ---: | ---: | ---: |
| Street | Original | 618 | 20.458 | 18.266 | 48.88 |
| Street | Boxes | 457.3 | 18.377 | 15.499 | 54.42 |
| Street | Hidden | 456.3 | 18.061 | 15.357 | 55.37 |
| Hospital | Original | 314.3 | 17.449 | 12.141 | 57.31 |
| Hospital | Boxes | 255.3 | 17.817 | 10.982 | 56.13 |
| Hospital | Hidden | 254.3 | 17.397 | 10.898 | 57.48 |

Street gained 2.081 ms with boxes, 86.8% of the 2.397 ms with no distant
buildings. Each Street visit improved. Hospital had no consistent gain.
The flat proxies obscure the gaps at the far end of the street. Future
proxies should preserve the skyline and openings. The benchmark excludes
music, movies and localization overlays. It does not change default gameplay.
