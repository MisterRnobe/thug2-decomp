"""Compare paired iPad routes. PVS windows include transitions, frame metrics do not."""
import argparse
from math import ceil, hypot
from pathlib import Path
import runpy
from statistics import mean, median

read_world = runpy.run_path(str(Path(__file__).with_name("ipad4-world.py")))["read"]
read_residency = runpy.run_path(str(Path(__file__).with_name("ipad4-residency.py")))["read"]


def read_run(path, city, test):
    actual, frames = read_world(path, skip_bad_profiles=True)
    if actual != city:
        raise ValueError(f"{path}: wrong map")
    rows = read_residency(path)
    ticks = []
    samples = candidates = rejected = hits = 0
    loaded = False
    for line in path.read_text().splitlines():
        if line.startswith("jump ") and line.split()[1].isdigit():
            tick = int(line.split()[1])
            if 300 <= tick < 3900 and (tick-300)%240 >= 60:
                ticks.append(tick)
        if line.startswith("pvs load "):
            loaded = "unmatched=0" in line.split()
        if line.startswith("frame ") and "GL=" in line and "GL=0" not in line.split():
            raise ValueError(line)
        if line.startswith("pvs_stats "):
            n, total, hidden, active, walls, enabled = map(int, line.split()[1:])
            if not (n == samples+120 and 0 <= hidden <= total and 0 <= active <= 120
                    and walls > 0 and enabled == 1):
                raise ValueError(f"{path}: {line}")
            samples = n
            candidates += total
            rejected += hidden
            hits += active
    if not candidates or loaded != test or bool(hits) != test or (not test and rejected):
        raise ValueError(f"{path}: invalid PVS control or missing coverage")
    print(f"cells {hits}/{samples} culled {rejected}/{candidates} ({rejected/candidates:.2%})")
    samples_by_tick = dict(zip(sorted(ticks), rows, strict=True))
    for f in frames:
        row = samples_by_tick[f.tick]
        for field, column in enumerate(("staticCalls", "staticIndices")):
            f.counters[column] = sum(v[field] for k, v in row.items() if k != "dynamicLayer")
    return frames


def metrics(frames):
    plain = [f for f in frames if not f.profile]
    detailed = [f.profile for f in frames if f.profile]
    wall = sorted(f.wall for f in plain)
    print(f"n={len(frames)} fps={1000/mean(f.wall for f in frames):.2f} "
          f"plainCPU={mean(f.cpu for f in plain):.3f} world={mean(f.world for f in plain):.3f} "
          f"p95={wall[ceil(.95*len(wall))-1]:.2f} >20ms={mean(t>20 for t in wall):.2%} "
          f"draws={mean(sum(p[k][1] for k in ('drawStatic','drawLayer','drawDirect')) for p in detailed):.2f} "
          f"tree={mean(p['tree'][0] for p in detailed):.3f} "
          f"visibility={mean(p['visibility'][0] for p in detailed):.3f}")


def compare(base, test):
    for name, run in (("BASE", base), ("TEST", test)):
        print(name, end=" ")
        metrics(run)
    a, b = [{(f.leg, f.tick): f for f in run if not f.profile} for run in (base, test)]
    if {leg for leg, _ in a} != {leg for leg, _ in b}:
        raise ValueError("route mismatch")
    common = a.keys() & b.keys()
    distance = {i: hypot(*(a[i].counters[k]-b[i].counters[k] for k in ("x","z"))) * .0254
                for i in common}
    aligned = sorted(i for i in common if all(a[i].counters[k] == b[i].counters[k]
                                              for k in ("x", "z", "riderY", "cameraY")))
    if aligned:
        print(f"same logged position and camera height: {len(aligned)} ticks")
        for field in ("staticCalls", "staticIndices"):
            diff = [b[i].counters[field]-a[i].counters[field] for i in aligned]
            print(f"{field} mean delta={mean(diff):+.3f} "
                  f"fewer={sum(d<0 for d in diff)} more={sum(d>0 for d in diff)}")
    legs = {leg for leg, _ in a}
    deltas = []
    for leg in sorted(legs):
        keys = [i for i in common if i[0] == leg]
        if keys and median(distance[i] for i in keys) <= 1:
            deltas.append(mean(b[i].world-a[i].world for i in keys))
    print(f"common plain ticks={len(common)} median XZ={median(distance.values()):.3f}m "
          f"matched legs={len(deltas)}/{len(legs)}")
    if deltas:
        print(f"matched legs world faster={sum(d<0 for d in deltas)} median delta={median(deltas):+.3f}ms")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path("out/ipad4"))
    parser.add_argument("maps", nargs="*", default=["BE", "BA", "BO"])
    args = parser.parse_args()
    combined = [[], []]
    for city in args.maps:
        runs = [read_run(args.root / f"pvs-{city}-{mode}.log", city, mode == "TEST")
                for mode in ("BASE", "TEST")]
        compare(*runs)
        for group, run in zip(combined, runs):
            group.extend(run)
    if len(args.maps) > 1:
        print("Combined")
        compare(*combined)
