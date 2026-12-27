"""Validation and paired comparisons for the Barcelona GLES diagnostic."""
from math import ceil
from statistics import mean, median

MODES = ("baseline", "nodraw", "tiny", "finish", "offscreen", "noop")


def validate_route(legs, variants):
    if len(legs) != 15 * len(MODES) or len(variants) != len(legs):
        raise ValueError("Incomplete GLES comparison")
    cities = [leg[0] for leg in legs[:15]]
    if len(set(cities)) != 15:
        raise ValueError("Duplicate location")
    for i, (leg, mode) in enumerate(zip(legs, variants)):
        lap, section = divmod(i, 15)
        if (mode != MODES[(lap + section) % len(MODES)] or leg[0] != cities[section]
                or leg[1:3] != (180 + i*300, 420 + i*300)):
            raise ValueError(f"Incorrect route or mode at {leg[0]} on lap {lap+1}")


def work(frame):
    return frame["pre_ms"] + frame["draw_ms"] + frame["swap_ms"] - frame["pace_ms"]


def report(rows, legs, variants, probes):
    validate_route(legs, variants)
    groups = {mode: {} for mode in MODES}
    if len(probes) != len(legs):
        raise ValueError("Missing GLES counters")
    for (name, a, b), mode, (actual, metrics) in zip(legs, variants, probes):
        n = metrics["frames"]
        if (actual != mode or not metrics["draws"] or metrics["errors"]
                or metrics["fences"] != (n if mode in ("finish", "offscreen") else 0)
                or metrics["swaps"] != (n if mode in ("noop", "offscreen") else 0)
                or bool(metrics["tiny"]) != (mode == "tiny")):
            raise ValueError(f"Invalid probe for {name} {mode}: {metrics}")
        frames = [r for r in rows if a <= r["tick"] < b]
        if (not frames or n < len(frames) or frames[0]["tick"] > a+15 or frames[-1]["tick"] < b-15
                or any(work(f) <= 0 or f["thread_ms"] < 0 for f in frames)):
            raise ValueError(f"Invalid frame samples for {name} {mode}")
        groups[mode][name] = frames

    print("GLES comparison, 15 locations each, four timed seconds per location")
    print("Mode        Loops/s   Work    p95    CPU   Pace   Draw   Swap   Skips  Calls  Finish*")
    for mode, group in groups.items():
        frames = [r for leg in group.values() for r in leg]
        times = sorted(map(work, frames))
        def avg(field):
            return mean(r[field] for r in frames)
        counters = [m for name, m in probes if name == mode]
        fence = sum(m["waited_ms"] for m in counters) / sum(m["frames"] for m in counters)
        print(f"{mode:11} {1000/(mean(times)+avg('pace_ms')):7.2f} {mean(times):6.2f} "
              f"{times[ceil(.95*len(times))-1]:6.2f} {avg('thread_ms'):6.2f} "
              f"{avg('pace_ms'):6.2f} {avg('draw_ms'):6.2f} {avg('swap_ms'):6.2f} "
              f"{sum(r['skips'] for r in frames):7.0f} {avg('calls'):6.1f} {fence:7.2f}")
    print("Times in ms per loop. Work excludes pacing. Swap includes glFinish if enabled.")
    print("* Average glFinish duration includes the last 0.5s of warm-up per leg.")
    print("Stage wall time per loop (ms). Pre excludes pacing. Counters* include active warm-up.")
    print("Mode            Pre   World   Part.   After    Post     HUD    Swap   Draws*    Viewports*")
    for mode, group in groups.items():
        complete = [f for leg in group.values() for f in leg if "stage" in f]
        if not complete:
            continue
        stages = [mean(values) for values in zip(*(f["stage"][::2] for f in complete), strict=True)]
        stages[0] -= mean(f["pace_ms"] for f in complete)
        counters = [m for name, m in probes if name == mode]
        n = sum(m["frames"] for m in counters)
        attempted = sum(m["draws"] for m in counters) / n
        tiny = sum(m["tiny"] for m in counters) / n
        print(f"{mode:11}" + "".join(f"{t:8.2f}" for t in stages) +
              f"{attempted:9.1f}" + (f"{tiny:14.1f}" if mode == "tiny" else "           n/a"))
    print("Mean work per location (ms)")
    print("Location   " + "".join(f"{mode:>11}" for mode in MODES))
    for name in groups["baseline"]:
        print(f"{name:11}" + "".join(f"{mean(map(work, g[name])):11.2f}" for g in groups.values()))
    print("Paired changes in elapsed time excluding pacing (second minus first, ms)")
    for ref, test in (("baseline", "noop"), ("baseline", "nodraw"), ("baseline", "tiny"),
                      ("tiny", "nodraw"), ("baseline", "finish"), ("finish", "offscreen")):
        deltas = [mean(map(work, groups[test][n])) - mean(map(work, groups[ref][n])) for n in groups[ref]]
        print(f"{ref:10} -> {test:10} mean={mean(deltas):+6.2f} median={median(deltas):+6.2f} "
              f"faster={sum(d < 0 for d in deltas)}/15")
    for mode, group in groups.items():
        sample = [r for leg in group.values() for r in leg if r["ticks"] == 1 and not r["skips"]]
        if sample:
            print(f"Single tick {mode:10} n={len(sample)} "
                  + " ".join(f"{key}={mean(r[key] for r in sample):.2f}"
                             for key in ("drawn_ms", "draw_ms", "swap_ms", "thread_ms", "calls")))
