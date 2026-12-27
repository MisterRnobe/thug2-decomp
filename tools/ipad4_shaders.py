"""Join buffered GLES timings with presented frames on the two-lap shader route."""
from collections import defaultdict
import math
import statistics

KINDS = ("compile", "link", "use", "upload", "first", "repeat", "state")


def validate_route(legs, variants):
    if (variants != ["baseline"] * 15 + ["revisit"] * 15 or len(legs) != 30 or
            [r[0] for r in legs[:15]] != [r[0] for r in legs[15:]] or
            len({r[0] for r in legs}) != 15 or
            any((r[1], r[2]) != (360 + 240*i, 540 + 240*i) for i, r in enumerate(legs))):
        raise ValueError("Incomplete shader itinerary")


def report(city, rows, legs, variants, samples, events, preloads=()):
    validate_route(legs, variants)
    if city not in ("BA", "BO", "BE"):
        raise ValueError("Unknown shader route")
    frames = {}
    for line in samples:
        _, tick, *values = line.split()
        tick = int(tick)
        if tick in frames or len(values) != 2 * len(KINDS):
            raise ValueError(f"Bad shader frame at {tick}")
        counts = list(map(int, values[::2]))
        times = list(map(float, values[1::2]))
        if min(counts) < 0 or any(not math.isfinite(t) or t < 0 for t in times):
            raise ValueError(f"Bad shader timing at {tick}")
        frames[tick] = dict(zip(KINDS, zip(counts, times)))
    trace = defaultdict(list)
    for line in events:
        _, tick, obj, kind, call, ms = line.split()
        if kind not in KINDS or not math.isfinite(float(ms)) or float(ms) < 0:
            raise ValueError("Invalid shader event")
        trace[int(tick)].append((float(ms), kind, call, int(obj)))
    if not frames or not trace or any(r["tick"] not in frames for r in rows):
        raise ValueError("Incomplete shader trace")
    for tick, sample in frames.items():
        for kind in ("compile", "link", "first"):
            if sample[kind][0] != sum(e[1] == kind for e in trace.get(tick, [])):
                raise ValueError(f"Missing {kind} event at {tick}")
    print(f"Shader route {city} (host time, no forced synchronization)")
    count = sum(n for n, _ in preloads)
    cost = sum(ms for _, ms in preloads)
    if preloads:
        if not count or any(n < 0 or not math.isfinite(ms) or ms < 0 for n, ms in preloads):
            raise ValueError("Invalid shader preload")
        print(f"  Preload {count} programs, {cost:.2f}ms")
    result = dict(shader_route=city, programs=count, cost=cost, laps=[])
    for name, lo, hi in (("startup", 1, 300), ("lap1", 300, 3900), ("lap2", 3900, 7500)):
        section = [f for tick, f in frames.items() if lo <= tick < hi]
        if not section:
            raise ValueError(f"Missing frames for {name}")
        recorded = [e for t, group in trace.items() if lo <= t < hi for e in group]
        print(f"  {name} incl. cuts: {len(section)} frames")
        for kind in KINDS:
            n = sum(f[kind][0] for f in section)
            ms = sum(f[kind][1] for f in section)
            calls = [e[0] for e in recorded if e[1] == kind]
            peak = f"{max(calls):.3f}" if calls else ("<1" if n else "-")
            print(f"    {kind:8} n={n:7} ms/frame={ms/len(section):7.3f} max_call_ms={peak}")
    def duration(r):
        return r["pre_ms"] + r["draw_ms"] + r["swap_ms"]
    for i, (name, start, end) in enumerate(legs):
        for row in rows:
            tick = int(row["tick"])
            if not start-60 <= tick < end or duration(row) < 75:
                continue
            phase = "cut" if tick < start else "timed"
            peak = max(trace.get(tick, []), default=None)
            longest = f"{peak[2]}({peak[1]},id={peak[3]}) {peak[0]:.2f}ms" if peak else "<1ms"
            costs = " ".join(f"{kind}={t:.2f}" for kind, (_, t) in frames[tick].items())
            print(f"  Outlier lap={1+i//15} {name} {phase} tick={tick} frame={duration(row):.2f}ms "
                  f"main={row['thread_ms']:.2f}ms {costs} longest={longest}")
    for lap in range(2):
        itinerary = legs[lap*15:(lap+1)*15]
        timed = [r for r in rows if any(a <= r["tick"] < b for _, a, b in itinerary)]
        if not timed:
            raise ValueError("Empty shader lap")
        totals = {kind: sum(frames[r["tick"]][kind][1] for r in timed) for kind in KINDS}
        print(f"  Timed lap {lap+1} {1000/statistics.mean(map(duration,timed)):.2f} fps, "
              f"{sum(duration(r) > 100 for r in timed)} over 100ms, total ms "
              + " ".join(f"{k}={v:.2f}" for k, v in totals.items()))

        full = [f for t, f in frames.items() if 300+3600*lap <= t < 3900+3600*lap]
        elapsed = sorted(map(duration, timed))
        all_times = [duration(r) for r in rows if 300+3600*lap <= r["tick"] < 3900+3600*lap]
        result["laps"].append(dict(times=elapsed, peak=max(all_times),
                                    first=sum(f["first"][0] for f in full),
                                    first_ms=sum(f["first"][1] for f in full),
                                    build_ms=sum(f[k][1] for f in full for k in ("compile","link"))))
    return result


def suite(runs):
    print("Shader suite. FPS and p95 exclude cuts. Peak, compile+link and first draws include cuts.")
    print("Map Programs Preload_ms Lap    FPS   p95_ms  Peak_ms  Build_ms  First_n  First_ms")
    groups = defaultdict(list)
    for run in sorted(runs, key=lambda r: (r["shader_route"], r["programs"])):
        for i, lap in enumerate(run["laps"], 1):
            ts = lap["times"]
            groups[bool(run["programs"]), i].extend(ts)
            print(f"{run['shader_route']:4} {run['programs']:7} {run['cost']:9.2f} {i:4} "
                  f"{1000/statistics.mean(ts):6.2f} {ts[math.ceil(.95*len(ts))-1]:8.2f} "
                  f"{lap['peak']:8.2f} {lap['build_ms']:9.2f} {lap['first']:8} {lap['first_ms']:9.2f}")
    maps = {warm: sorted(run["shader_route"] for run in runs if bool(run["programs"]) == warm)
            for warm in (False, True)}
    if maps[True] and maps[False] and maps[True] != maps[False]:
        print("Skipping pooled results because map coverage differs.")
        return
    for (warm, lap), ts in sorted(groups.items()):
        print(f"{'preloaded' if warm else 'on demand'} lap {lap}: {len(ts)} frames "
              f"{1000/statistics.mean(ts):.2f} fps p95={sorted(ts)[math.ceil(.95*len(ts))-1]:.2f}ms")
