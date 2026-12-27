"""Summarize the last iPad diagnostic route and its stationary effects passes."""
import argparse
from collections import Counter
import math
from pathlib import Path
import re
import statistics
import sys


STAGES = ("before_world", "world", "particles", "after_particles", "post", "hud_and_setup", "swap_call")


# "city map" comes from the requested level, independently of the compiled
# route. Check the actual legs as well so a mismatched binary cannot pass.
ROUTES = {
    "BA": "Guell Bull Hospital Spiral Sants Bridge Waterfront Return Harbor West East Center Park Plaza Street".split(),
    "BO": "Hospital BigDig Street Switch Square StateHouse GovCenter Subway Gurney Jeers Harbor Segway BeatBox Fire Finest".split(),
    "BE": "Checkpoint Tunnel Victory Alley Zoo Patio HighScore Roof Phil Blue Red Yellow Green Team Tagger".split(),
}


def validate_route(city, legs):
    if city not in ROUTES or [name for name, _, _ in legs] != ROUTES[city] * 2:
        raise ValueError(f"Itinerary does not match {city}")


def staging_summary(city, legs, memory, released, preloads):
    names = [name for name, _, _ in legs]
    if names != ROUTES.get(city) or [m["leg"] for m in memory] != names:
        raise ValueError("Incomplete staging itinerary")
    if not preloads or len(preloads) != len(released) or any(x < 0 for x in released):
        raise ValueError("Missing staging counters")
    if sum(released) and any(n < 24 * int(p["vertices"]) for n, p in zip(released, preloads)):
        raise ValueError("Partial staging release")
    # The first sample precedes texture warmup. Compare the same subsequent cuts.
    results = {}
    for key in ("footprint", "resident"):
        values = [int(m[key]) for m in memory]
        if min(values) <= 0:
            raise ValueError("Invalid memory sample")
        results[key] = values[1:]
    print(f"Staging {city} released={sum(released)} " +
          " ".join(f"{k}={statistics.median(v)/1e6:.3f}MB" for k,v in results.items()))
    return dict(staging=city, released=sum(released), samples=results,
                vertices=[int(p["vertices"]) for p in preloads])


def staging_suite(runs):
    for city in sorted({run["staging"] for run in runs}):
        pair = sorted((r for r in runs if r["staging"] == city), key=lambda r: r["released"])
        if len(pair) == 1:
            continue
        if len(pair) != 2 or pair[0]["released"] or not pair[1]["released"] or pair[0]["vertices"] != pair[1]["vertices"]:
            raise ValueError(f"Unmatched staging runs for {city}")
        for key in ("footprint", "resident"):
            before, after = (p["samples"][key] for p in pair)
            saved = [a-b for a,b in zip(before, after, strict=True)]
            print(f"{city} {key} median paired saving={statistics.median(saved)/1e6:+.3f}MB "
                  f"lower={sum(s > 0 for s in saved)}/{len(saved)}")


def rig_summary(samples):
    totals = Counter()
    wins = 0
    for batch in samples:
        if (batch["calls"] != 512 or batch["errors"] or not 0 < batch["bones"] <= 64 * 512
                or min(batch["base_ns"], batch["direct_ns"]) <= 0):
            raise ValueError(f"Invalid skeleton comparison: {batch}")
        totals.update(batch)
        wins += batch["direct_ns"] < batch["base_ns"]
    us = totals["calls"] * 1000
    return (f"Rig calls={totals['calls']} bones={totals['bones']} "
            f"us/pose={totals['base_ns']/us:.3f}->{totals['direct_ns']/us:.3f} "
            f"faster={wins}/{len(samples)} batches")


def validate_skin(city, legs, variants, counts):
    validate_route(city, legs)
    if (len(counts) != 30 or variants != variants[:2] * 15 or
            set(variants) != {"baseline", "skin"}):
        raise ValueError("Incomplete skin comparison")
    totals = {"baseline": Counter(), "skin": Counter()}
    for i, (mode, c, (_, start, end)) in enumerate(zip(variants, counts, legs, strict=True)):
        if (start, end) != (360 + 240*i, 540 + 240*i):
            raise ValueError("Unexpected skin comparison timing")
        if (c["errors"] or c["checked"] <= 0 or not 0 <= c["single"] <= c["vertices"] or
                not math.isfinite(c["ms"]) or c["ms"] <= 0 or c["vertices"] <= 0 or
                c["compact"] != (c["vertices"] if mode == "skin" else 0)):
            raise ValueError(f"Invalid skin data on leg {i} ({mode}): {c}")
        totals[mode].update(c)
    return totals


def validate_particle(city, legs, variants, counts):
    validate_route(city, legs)
    if (len(counts) != 30 or variants != variants[:2] * 15 or
            set(variants) != {"baseline", "particle"}):
        raise ValueError("Incomplete particle comparison")
    totals = {"baseline": Counter(), "particle": Counter()}
    for i, (mode, c, (_, start, end)) in enumerate(zip(variants, counts, legs, strict=True)):
        if (start, end) != (360 + 240*i, 540 + 240*i):
            raise ValueError("Unexpected particle comparison timing")
        draws = c["full"] + c["reduced"]
        if (c["errors"] or min(c["full"], c["reduced"]) < 0 or
                c["specialized"] != (draws if mode == "particle" else 0)):
            raise ValueError(f"Invalid particle program on leg {i} ({mode}): {c}")
        totals[mode].update(c)
    if any(not c["full"] and not c["reduced"] for c in totals.values()):
        raise ValueError("Missing particle draws")
    return totals


def validate_discard(city, legs, variants, counts):
    validate_route(city, legs)
    if (len(counts) != 30 or variants != variants[:2] * 15 or
            set(variants) != {"baseline", "discard"}):
        raise ValueError("Incomplete discard comparison")
    total = Counter()
    for i, (mode, c, (_, start, end)) in enumerate(zip(variants, counts, legs, strict=True)):
        if (start, end) != (360 + 240*i, 540 + 240*i):
            raise ValueError("Unexpected discard comparison timing")
        if (c["errors"] or not 0 <= c["skipped"] <= c["tested"] <= c["draws"] or
                (mode == "baseline" and c["skipped"])):
            raise ValueError(f"Invalid discard measurements on leg {i} ({mode}): {c}")
        if mode == "discard":
            total.update(c)
    if not total["skipped"]:
        raise ValueError("No opaque shader draws")
    return total


def continuous_ride(leg):
    """Reject idle spawns and abrupt position resets, including vertical cuts."""
    distance = 0.0
    for a, b in zip(leg, leg[1:]):
        seconds = (b["tick"] - a["tick"]) / 60
        step = math.sqrt(sum((a[k] - b[k])**2 for k in ("x", "riderY", "z"))) * .0254
        if seconds <= 0 or step > 45 * seconds:
            return False
        distance += math.hypot(a["x"] - b["x"], a["z"] - b["z"]) * .0254
    return distance >= 1


def wait_summary(frames):
    states = Counter()
    waiting = Counter()
    for frame in frames:
        for stage, call, blocked, runnable, other in frame.get("polls", ()):
            states.update(waiting=blocked, running=runnable, other=other)
            if blocked:
                waiting[STAGES[stage], call] += blocked
    if not states:
        return
    total = sum(states.values())
    print(f"  Mach samples={total} waiting={states['waiting']} ({100*states['waiting']/total:.1f}%) "
          f"running/runnable={states['running']} other={states['other']}")
    if len([n for n in states.values() if n]) == 1:
        print("  Only one Mach state observed. Discard state percentages and wait attribution.")
        return
    for (stage, call), count in waiting.most_common():
        print(f"    {stage:16} {call:22} {count:6} ({100*count/states['waiting']:5.1f}% of waits)")


def upload_summary(frames):
    if not frames or "uploads" not in frames[0]:
        return
    totals = {key: int(sum(r.get(key, 0) for r in frames))
              for key in ("uploads", "uploadVertices", "compiled", "deferred")}
    print("  Geometry " + " ".join(f"{key}={value}" for key, value in totals.items()))


def long_call_summary(frames):
    elapsed = Counter()
    count = Counter()
    peak = Counter()
    for r in frames:
        for index, name, ms in r.get("longgl", ()):
            key = STAGES[index], name
            count[key] += 1
            elapsed[key] += ms
            peak[key] = max(peak[key], ms)
    if elapsed:
        print("  GL calls >=1 ms (wall time, including preemption)")
        for key, ms in elapsed.most_common():
            stage, name = key
            print(f"    {stage:16} {name:22} n={count[key]:5} mean/frame={ms/len(frames):6.2f} ms "
                  f"max={peak[key]:6.2f} ms")


def stage_summary(frames):
    # Mach CPU accounting is sampled separately from the wall clock. Keep
    # signed residuals to avoid bias from rounding short intervals.
    valid = [r for r in frames if "stage" in r]
    if not valid:
        return
    for label, sample in (("all", valid), ("over 100 ms", [r for r in valid if
            r["pre_ms"] + r["draw_ms"] + r["swap_ms"] > 100])):
        if not sample:
            continue
        print(f"Frame stages {label} ({len(sample)}/{len(frames)} frames)")
        times = [statistics.mean(column) for column in zip(*(r["stage"] for r in sample), strict=True)]
        pairs = list(zip(times[::2], times[1::2]))
        pairs.append((sum(times[::2]), sum(times[1::2])))
        if any(cpu > wall for wall, cpu in pairs):
            print("  Mach CPU accounting crosses stage boundaries. Signed residuals are not wait times.")
        for name, (wall, cpu) in zip((*STAGES, "total"), pairs, strict=True):
            print(f"  {name:16} wall={wall:6.2f} ms thread={cpu:6.2f} ms residual={wall-cpu:6.2f} ms")

        long_call_summary(sample)
        wait_summary(sample)

def city_summary(rows, legs):
    # World units are inches. Ignore cuts, respawns and near-stationary frames.
    moving, timed = [], []
    def report(name, frames):
        if not frames:
            raise ValueError(f"no samples for {name}")
        times = [r["pre_ms"] + r["draw_ms"] + r["swap_ms"] for r in frames]
        seconds = sum(times) / 1000
        p95 = sorted(times)[math.ceil(.95 * len(times)) - 1]
        distance = sum(r["distance"] for r in frames if r["moving"])
        print(f"{name:12} {len(frames):4} frames {seconds:6.2f}s {len(frames)/seconds:5.2f} fps "
              f"p95={p95:6.2f}ms {distance:5.0f}m "
              + " ".join(f"{'pre_merge_calls' if key == 'calls' and 'merge_rate' in frames[0] else key}={statistics.mean(r[key] for r in frames):.1f}"
                         for key in ("thread_ms", "pre_ms", "draw_ms", "swap_ms", "calls", "sprites")))

    if len(legs) != 15 or len({name for name, _, _ in legs}) != 15:
        raise ValueError("incomplete city itinerary")
    measurements = {}
    for name, start, end in legs:
        segment = []
        for prev, r in zip(rows, rows[1:]):
            if not start <= r["tick"] < end:
                continue
            distance = .0254 * math.hypot(r["x"] - prev["x"], r["z"] - prev["z"])
            steps = r["tick"] - prev["tick"]
            r["distance"] = distance
            r["moving"] = steps > 0 and .3 <= distance * 60 / steps <= 45
            segment.append(r)
            if r["moving"]:
                moving.append(r)
        if not segment or segment[0]["tick"] > start + 30 or segment[-1]["tick"] < end - 30:
            raise ValueError(f"incomplete {name} segment")
        report(name, segment)
        measurements[name] = segment
        timed.extend(segment)
    report("Overall", timed)
    report("Moving", moving)
    stopped = [r for r in timed if not r["moving"]]
    if stopped:
        report("Other", stopped)
    upload_summary(timed)
    stage_summary(timed)
    return measurements


def noop_summary(frames):
    """Separate the 60 Hz loop's pacing interval from work on the critical path."""
    if not all("pace_ms" in f and f["pace_ms"] >= 0 for f in frames):
        raise ValueError("Missing or invalid frame pacing data")
    ticks = sum(r["ticks"] for r in frames)
    if not ticks or not any(r["queued"] and r["calls"] for r in frames):
        raise ValueError("No simulation or scene preparation")
    times = [r["pre_ms"] + r["draw_ms"] + r["swap_ms"] - r["pace_ms"] for r in frames]
    if min(times) < 0:
        raise ValueError("Pacing exceeds frame time")
    times.sort()
    print(f"  Excluding pacing: mean={statistics.mean(times):.2f} ms "
          f"p95={times[math.ceil(.95*len(times))-1]:.2f} ms "
          f"over budget={sum(t > 1000/60 for t in times)}/{len(times)}")
    print(f"  Ticks={ticks:.0f} skipped={sum(r['skips'] for r in frames):.0f} "
          f"pacing={statistics.mean(r['pace_ms'] for r in frames):.2f} ms/frame")
    phases = ("system", "logic", "objects", "qb", "anim", "models", "movement",
              "rays", "events", "pose", "rig", "input")
    totals = {k: sum(r[k + "_ms"] for r in frames) for k in phases}
    print("  Instrumented work (elapsed, exclusive scopes)")
    for k, elapsed in sorted(totals.items(), key=lambda item: -item[1]):
        print(f"    {k:12} {elapsed/ticks:6.3f} ms/tick")
    simulation = sum(totals.values())
    print(f"  Simulation scopes {simulation/ticks:.3f} ms/tick {simulation/len(frames):.3f} ms/frame")
    print(f"  Render scopes {statistics.mean(r['drawn_ms'] for r in frames):.3f} ms/frame")
    # Compare like-for-like frames as a cross-check when the driver drops draws.
    single = [r for r in frames if r["ticks"] == 1 and not r["skips"]]
    if single:
        print(f"  Single-tick frames ({len(single)}): "
              + " ".join(f"{key}={statistics.mean(r[key] for r in single):.2f}"
                         for key in ("drawn_ms", "draw_ms", "swap_ms", "calls", "queued")))


def compare_city(rows, legs, variants):
    if len(legs) != 30 or len(variants) != len(legs):
        raise ValueError("incomplete paired route")
    alternate = next((v for v in ("skin", "particle", "discard", "mip", "cached", "stream", "batch", "resident", "combined", "layers", "revisit", "noop", "hidden", "gles", "sampling") if v in variants), "optimized")
    groups = {"baseline": [], alternate: []}
    for i, (leg, variant) in enumerate(zip(legs, variants)):
        if variant not in groups or (i >= 15 and
                (leg[0] != legs[i-15][0] or variants[i-15] == variant)):
            raise ValueError(f"unpaired leg {leg[0]}")
        groups[variant].append(leg)

    def duration(group):
        return sum(r["pre_ms"] + r["draw_ms"] + r["swap_ms"] for r in group)

    # Report time order as well as A/B. First visibility can cause uploads
    # that disappear when the same streets are visited again.
    for lap, itinerary in enumerate((legs[:15], legs[15:]), 1):
        timed = [r for r in rows if any(a <= r["tick"] < b for _, a, b in itinerary)]
        if not timed:
            raise ValueError(f"empty lap {lap}")
        times = sorted(r["pre_ms"] + r["draw_ms"] + r["swap_ms"] for r in timed)
        seconds = sum(times)/1000
        p95 = times[math.ceil(.95 * len(times)) - 1]
        print(f"Lap {lap}: {len(timed)} frames {seconds:.2f}s {len(timed)/seconds:.2f} fps "
              f"p95={p95:.2f} ms slow={sum(t > 100 for t in times)}")
        upload_summary(timed)
        long_call_summary(timed)

    results = {}
    for variant, route in groups.items():
        print(f"City {variant}")
        if alternate in ("noop", "cached", "stream", "batch", "resident", "combined", "layers"):
            noop_summary([r for r in rows if any(a <= r["tick"] < b for _, a, b in route)])
        results[variant] = city_summary(rows, route)
    for variant, route in results.items():
        timed = [r for segment in route.values() for r in segment]
        if timed and {"ticks", "objects_ms", "qb_ms"} <= timed[0].keys():
            ticks = sum(r["ticks"] for r in timed)
            if ticks:
                objects = sum(r["objects_ms"] for r in timed) / ticks
                qb = sum(r["qb_ms"] for r in timed) / ticks
                print(f"{variant}: objects={objects:.4f} qb={qb:.4f} "
                      f"combined={objects+qb:.4f} ms/tick ({ticks:.0f} ticks)")
        slow = [r for r in timed if r["pre_ms"] + r["draw_ms"] + r["swap_ms"] > 100]
        print(f"{variant}: {len(slow)}/{len(timed)} over 100 ms ({100*len(slow)/len(timed):.1f}%)")
        if alternate == "layers":
            for name, segment in route.items():
                worst = max(segment, key=lambda frame: duration([frame]))
                ms = duration([worst])
                if ms > 100:
                    stage = ""
                    if "stage" in worst:
                        longest = max(zip(worst["stage"][::2], STAGES, strict=True))
                        stage = f" longest={longest[1]} {longest[0]:.2f}ms"
                    print(f"  Spike {name} tick={worst['tick']:.0f} frame={ms:.2f}ms{stage}")
        for label, sample in (("all", timed), ("slow", slow)):
            if sample and all(r["thread_ms"] >= 0 for r in sample):
                wall = duration(sample)/len(sample)
                cpu = statistics.mean(r["thread_ms"] for r in sample)
                print(f"  {label} wall={wall:.2f} ms thread={cpu:.2f} ms off-CPU={wall-cpu:.2f} ms")
    wins = 0
    print("Paired results (negative time delta is faster)")
    for name, base in results["baseline"].items():
        new = results[alternate][name]
        delta = duration(new)/len(new) - duration(base)/len(base)
        wins += delta < 0
        print(f"{name:12} {delta:+6.2f} ms/frame")
    print(f"Faster on {wins}/{len(groups['baseline'])} legs")
    return results


def summary(path, require_native=False):
    rows, fields, passes = [], [], {}
    strict = started = False
    checkpoints, failures = [], []
    components = {}
    legs, variants, finish = [], [], 975
    probes = []
    shader_frames, shader_events, shader_preloads = [], [], []
    city = requested_city = None
    static_batch = False
    resident_counts = []
    uploaded = 0
    states = []
    particle_scale = None
    skin_counts = []
    rig_counts = []
    memory, released = [], []
    particle_counts = []
    discard_counts = []
    mip_counts = []
    noop_counts = []
    preloads = []
    pending_stage = None
    gpu_passes = {}
    with open(path, encoding="utf-8") as log:
        for line in log:
            if line.startswith("diagnostic: THUG2 "):
                started, strict = True, False
                checkpoints.clear()
                preloads.clear()
                failures.clear()
                components.clear()
                gpu_passes.clear()
                legs, variants, finish = [], [], 975
                particle_scale = None
                skin_counts.clear()
                rig_counts.clear()
                memory.clear()
                released.clear()
                particle_counts.clear()
                discard_counts.clear()
                mip_counts.clear()
                noop_counts.clear()
                probes.clear()
                static_batch = False
                resident_counts.clear()
                uploaded = 0
                states.clear()
                shader_frames.clear()
                shader_events.clear()
                shader_preloads.clear()
                city = None
                requested = re.search(r" -level (\w+)", line)
                requested_city = requested.group(1) if requested else None
            elif line.startswith("shader_preload "):
                values = dict(x.split("=") for x in line.split()[1:])
                if int(values["GL"], 16):
                    raise ValueError(f"GL error at shader preload: {values['GL']}")
                shader_preloads.append((int(values["programs"]), float(values["ms"])))
            elif line.startswith("shader_frame "):
                shader_frames.append(line)
            elif line.startswith("shader_event "):
                shader_events.append(line)
            elif line.startswith("city map "):
                city = line.split()[2]
            elif line.startswith("stage_memory "):
                memory.append(dict(pair.split("=") for pair in line.split()[1:]))
            elif line.startswith("level_staging "):
                released.append(int(line.split("released_bytes=")[1]))
            elif "Level VBO upload failed" in line:
                raise ValueError(line.strip())
            elif line.startswith("preload pages="):
                metrics = dict(pair.split("=") for pair in line.split()[1:])
                if int(metrics["GL"], 16):
                    raise ValueError(f"GL error at preload: {metrics['GL']}")
                preloads.append(metrics)
            elif line.startswith("resident uploaded="):
                info = dict(pair.split("=") for pair in line.split()[1:])
                uploaded = int(info["uploaded"])
                if uploaded <= 0 or int(info["errors"]):
                    raise ValueError(f"Static buffer upload failed: {line.strip()}")
                print(line.strip())
            elif line.startswith("glresident "):
                resident_counts.append({k: int(v) for k, v in
                                        (item.split("=") for item in line.split()[1:])})
            elif line.startswith("static strips="):
                counts = dict(pair.split("=") for pair in line.split()[1:])
                if int(counts["strips"]) <= 0 or int(counts["storage"]) <= 0:
                    raise ValueError("No static geometry prepared")
                static_batch = True
                print(line.strip())
            elif line.startswith(("glcache ", "glstream ", "glbatch ", "gllayers ")):
                states.append({k: float(v) for k, v in (pair.split("=") for pair in line.split()[1:])})
            elif line.startswith("glprobe "):
                _, mode, *pairs = line.split()
                probes.append((mode, {k: float(v) for k, v in (pair.split("=") for pair in pairs)}))
            elif line.startswith("noop draws="):
                noop_counts.append({k: int(v) for k, v in (x.split("=") for x in line.split()[1:])})
            elif line.startswith("rig_probe "):
                rig_counts.append({k: int(v) for k, v in (pair.split("=") for pair in line.split()[1:])})
            elif line.startswith("skin_probe "):
                skin_counts.append({key: (float(value) if key == "ms" else int(value))
                                    for key, value in (pair.split("=") for pair in line.split()[1:])})
            elif line.startswith("particle_scale "):
                particle_scale = int(line.split()[1])
            elif line.startswith("particle_probe full="):
                particle_counts.append({key: int(value) for key, value in
                                        (pair.split("=") for pair in line.split()[1:])})
            elif line.startswith("discard draws="):
                discard_counts.append({key: int(value) for key, value in
                                       (pair.split("=") for pair in line.split()[1:])})
            elif line.startswith("mip images="):
                mip_counts.append(dict((key, int(value)) for key, value in
                                       (pair.split("=") for pair in line.split()[1:])))
            elif line.startswith("city variant "):
                variants.append(line.split()[2])
            elif line.startswith("city leg "):
                _, _, name, start, end, stop = line.split()
                finish = int(stop)
                legs.append((name, int(start), int(end)))
            elif line.startswith("route gpu "):
                _, _, index, mode, *values = line.split()
                metrics = dict(pair.split("=") for pair in values)
                if int(metrics.pop("GL"), 16):
                    raise ValueError(f"GL error in GPU pass {index}")
                gpu_passes[int(index)] = mode, {k: float(v) for k, v in metrics.items()}
            elif line.startswith("component "):
                _, kind, ticks, calls, suspended, total, own = line.split()
                samples = int(ticks)
                if samples:
                    components[int(kind, 16)] = (float(own)/samples, float(total)/samples,
                                                  int(calls)/samples, int(suspended)/samples)
            elif line.startswith("range checks="):
                counts = dict(pair.split("=") for pair in line.split()[1:])
                if int(counts["errors"]) or not int(counts["checks"]):
                    raise ValueError(f"Level visibility validation failed: {line.strip()}")
                print(line.strip())
            elif line.startswith("native-only: compatibility shaders disabled"):
                strict = True
            elif line.startswith("native-only: frames="):
                metrics = dict(pair.split("=") for pair in line.split()[1:])
                checkpoints.append((int(metrics["frames"]), int(metrics["blocked_total"])))
            elif line.startswith(("native-only: blocked ", "reject ")) or "shader unavailable" in line:
                failures.append(line.strip())
            if line.startswith("diagnostic: THUG2 ") or line.startswith("jump tick "):
                fields = line.split()[1:] if line.startswith("jump ") else []
                pending_stage = None
                polls, longgl = [], []
                rows.clear()
                passes.clear()
            elif fields and line.startswith("phase "):
                _, tick, *values = line.split()
                pending_stage = int(tick), list(map(float, values))
            elif fields and line.startswith("longgl "):
                _, tick, stage, call, ms = line.split()
                if (not pending_stage or int(tick) != pending_stage[0] or
                        not 0 <= int(stage) < len(STAGES) or not math.isfinite(float(ms)) or float(ms) < 1):
                    raise ValueError(f"invalid GL duration at tick {tick}")
                longgl.append((int(stage), call, float(ms)))
            elif fields and line.startswith("poll "):
                _, tick, stage, call, waiting, running, other = line.split()
                counts = (int(waiting), int(running), int(other))
                if (not pending_stage or int(tick) != pending_stage[0] or
                        not 0 <= int(stage) < len(STAGES) or min(counts) < 0):
                    raise ValueError(f"invalid thread sample at tick {tick}")
                polls.append((int(stage), call, *counts))
            elif fields and line.startswith("jump "):
                rows.append(dict(zip(fields, map(float, line.split()[1:]), strict=True)))
                if pending_stage is not None:
                    tick, values = pending_stage
                    if tick != rows[-1]["tick"] or len(values) != 2 * len(STAGES) or not all(
                            math.isfinite(x) and x >= 0 for x in values):
                        raise ValueError(f"invalid stage timings at tick {tick}")
                    if longgl:
                        rows[-1]["longgl"] = longgl
                        longgl = []
                    if polls:
                        rows[-1]["polls"] = polls
                        polls = []
                    rows[-1]["stage"] = values
                    pending_stage = None
            elif line.startswith("route effects "):
                _, _, index, mode, *values = line.split()
                metrics = dict(pair.split("=") for pair in values)
                passes[int(index)] = mode, float(metrics["fps"])

    if not rows or rows[-1]["tick"] < finish or (legs and legs[-1][2] != finish):
        raise ValueError(f"{path}: incomplete route")
    if rig_counts:
        print(rig_summary(rig_counts))
    if "skin" in variants or skin_counts:
        totals = validate_skin(requested_city, legs, variants, skin_counts)
        for (_, start, end), c in zip(legs, skin_counts, strict=True):
            segment = [r for r in rows if start <= r["tick"] < end]
            if not segment:
                raise ValueError("No frames in skin interval")
            # Timers cover the whole measured leg, not individual samples.
            for row in segment:
                row["leg_skin_ms"] = c["ms"] / len(segment)
                row["leg_vertices"] = c["vertices"] / len(segment)
        for label, c in totals.items():
            print(f"Skin {label}: vertices={c['vertices']} single={c['single']} "
                  f"checked={c['checked']} ns/vertex={1e6*c['ms']/c['vertices']:.2f}")
    if "particle" in variants or particle_counts:
        if any("shader unavailable" in message for message in failures):
            raise ValueError("Shader compilation failure")
        for mode, counts in validate_particle(requested_city, legs, variants, particle_counts).items():
            if particle_scale not in (1, 4) or (particle_scale == 4 and not counts["reduced"]) or (
                    particle_scale == 1 and counts["reduced"]):
                raise ValueError(f"Particle draws disagree with scale {particle_scale}")
            print(f"Particles {mode}: full={counts['full']} reduced={counts['reduced']} "
                  f"specialized={counts['specialized']}")
    if "discard" in variants or discard_counts:
        if any("shader unavailable" in message for message in failures):
            raise ValueError("Shader compilation failure")
        counts = validate_discard(requested_city, legs, variants, discard_counts)
        print(f"Discard draws={counts['draws']} tested={counts['tested']} skipped={counts['skipped']} "
              f"({100*counts['skipped']/counts['tested']:.1f}%)")
    if "mip" in variants or mip_counts:
        validate_route(requested_city, legs)
        if (len(mip_counts) != 30 or len(legs) != 30 or len(variants) != 30 or
                variants != variants[:2] * 15 or set(variants) != {"baseline", "mip"}):
            raise ValueError("Incomplete mip comparison")
        for i, (mode, counts, (_, start, end)) in enumerate(zip(variants, mip_counts, legs, strict=True)):
            if (start, end) != (360 + 240*i, 540 + 240*i):
                raise ValueError("Unexpected mip comparison timing")
            if counts["errors"] or not counts["images"] or not counts["bytes"] or (
                    (counts["filtered"] > 0) != (mode == "mip")):
                raise ValueError(f"Invalid mip measurements on leg {i} ({mode}): {counts}")
        print(f"Mip uploads {mip_counts[-1]['images']} extra={mip_counts[-1]['bytes']} bytes "
              f"filtered binds={sum(c['filtered'] for c in mip_counts)}")
    if shader_frames or shader_events or "revisit" in variants:
        import ipad4_shaders
        if requested_city != city:
            raise ValueError("Launch and route disagree")
        shader_run = ipad4_shaders.report(city, rows, legs, variants, shader_frames, shader_events, shader_preloads)
    if "noop" in variants and "nodraw" not in variants:
        if variants != ["baseline", "noop"] * 15 or len(noop_counts) != 15:
            raise ValueError("Incomplete no-op comparison")
        for counts, (_, a, b) in zip(noop_counts, legs[1::2], strict=True):
            if counts["draws"] <= 0 or counts["swaps"] < sum(a <= r["tick"] < b for r in rows):
                raise ValueError("Missing suppressed draws or swaps")
        print("No-op including warm-up: " + " ".join(
            f"{k}={sum(c[k] for c in noop_counts)}" for k in ("draws", "swaps", "cold")))
    if states or any(v in variants for v in ("cached", "stream", "batch", "resident", "combined", "layers")):
        alt = next((v for v in ("cached", "stream", "batch", "resident", "combined", "layers") if v in variants), None)
        order = ["baseline", alt]
        if alt == "combined" and variants[0] == alt:
            order.reverse()
        if len(states) != 30 or variants != order * 15:
            raise ValueError("Incomplete state comparison")
        if alt in ("resident", "combined"):
            if not static_batch or not uploaded or len(resident_counts) != 30:
                raise ValueError("Missing static VBO/IBO measurements")
            for mode, counts, draws in zip(variants, states, resident_counts, strict=True):
                if alt == "combined" and mode == "baseline":
                    if any(draws.values()) or counts["merged"]:
                        raise ValueError(f"Static path active in baseline: {draws}")
                    counts.update(draws)
                    continue
                active, idle = ("gpu", "client") if mode == alt else ("client", "gpu")
                if draws["missed"] or draws[idle] or draws[active] <= 0:
                    raise ValueError(f"Invalid static buffer selection in {mode}: {draws}")
                counts.update(draws)
        for mode, counts in zip(variants, states):
            if counts["frames"] <= 0 or counts.get("errors", 0):
                raise ValueError(f"Invalid {mode} counters: {counts}")
            if alt == "cached" and ((counts["saved"] > 0) != (mode == alt) or counts["saved"] > counts["requests"]):
                raise ValueError(f"Invalid cache selection: {counts}")
            if alt == "layers":
                if counts.keys() != {"frames", "draws", "continued", "programs", "textures", "units",
                                     "attributes", "pointers", "errors"}:
                    raise ValueError("Incomplete layer counters")
                if not 0 <= counts["continued"] <= counts["draws"] or (mode == "baseline" and counts["continued"]):
                    raise ValueError(f"Invalid layer counters: {counts}")
                if any(not math.isfinite(value) or value < 0 for value in counts.values()):
                    raise ValueError(f"Invalid layer counters: {counts}")
            if alt in ("batch", "resident", "combined") and (not 0 <= counts["merged"] <= counts["strips"] or
                                   not 0 <= counts.get("layered", 0) <= counts["merged"] or
                                   (mode != alt and counts["bytes"]) or
                                   (static_batch and (counts["bytes"] or counts["merged"] != counts["layered"])) or
                                   (not static_batch and counts["merged"] and not counts["bytes"]) or
                                   (alt == "batch" and mode != alt and counts["merged"])):
                raise ValueError(f"Invalid batch counters: {counts}")
            if alt == "stream" and (counts["uploads"] > 0) != (mode == alt):
                raise ValueError(f"Invalid VBO selection: {counts}")
        if alt in ("batch", "resident", "combined") and city:
            if len(legs) != 30 or any((a, b) != (360 + 240*i, 540 + 240*i)
                                      for i, (_, a, b) in enumerate(legs)):
                raise ValueError("Unexpected batch comparison timing")
            for (_, start, end), counts in zip(legs, states):
                # The engine counts logical strips in stats.direct. Only the
                # per-leg probe sees which of those shared a glDrawElements.
                for row in rows:
                    if start <= row["tick"] < end:
                        row["merge_rate"] = counts["merged"] / counts["frames"]
                        row["layer_rate"] = counts["layered"] / counts["frames"]
                        row["copy_rate"] = counts["bytes"] / counts["frames"]
        if alt == "layers":
            if city not in ("BA", "BE", "BO") or city != requested_city:
                raise ValueError(f"Layer route {city} does not match launch level {requested_city}")
            if not any(c["continued"] for c in states):
                raise ValueError("No layer state reused")
            print(f"Layer route {city}")
            if len(legs) != 30 or any((a, b) != (360 + 240*i, 540 + 240*i)
                                      for i, (_, a, b) in enumerate(legs)):
                raise ValueError("Unexpected layer comparison timing")
        for mode in ("baseline", alt):
            totals = Counter()
            for v, c in zip(variants, states):
                if v == mode:
                    totals.update(c)
            n = totals.pop("frames")
            print(f"{mode} per frame: " + " ".join(f"{k}={v/n:.3f}" for k, v in totals.items()))
    if require_native:
        if failures:
            raise ValueError(failures[0])
        if not started or not strict or not checkpoints or checkpoints[0][0] != 1 or checkpoints[-1][0] < len(rows):
            raise ValueError("missing native-only startup or frame checkpoints")
        if any(total for _, total in checkpoints) or any(r[k] for r in rows for k in ("blocked", "mesh", "fallbackQuads")):
            raise ValueError("compatibility draws detected")
        if not any(r["queued"] and r["passes"] for r in rows):
            raise ValueError("empty mobile scene queue")
        print(f"Native-only route verified, {len(rows)} samples, zero blocked draws through frame {checkpoints[-1][0]}")
    print(path)
    if preloads:
        print(f"Preload {sum(int(m['uploads']) for m in preloads)} transfers "
              f"{sum(int(m['vertices']) for m in preloads)} vertices "
              f"{sum(float(m['ms']) for m in preloads):.2f} ms submission time")
    if legs:
        if not {"x", "z"} <= set(fields):
            raise ValueError("missing rider positions")
        if any(b["tick"] < a["tick"] for a, b in zip(rows, rows[1:])):
            raise ValueError("out-of-order route frames")
    if components:
        registry = Path(__file__).resolve().parents[1] / "src/app/component_types.cpp"
        names = {0: "GameEntity::own_update"}
        if registry.exists():
            pattern = r"\.type\s*=\s*(0x[\da-fA-F]+).*?create_with<&[\w:]+::(\w+)::"
            for key, name in re.findall(pattern, registry.read_text()):
                names.setdefault(int(key, 16), name)
        print("Component timings per sampled tick (ms, including warm-up)")
        for key, (own, total, calls, suspended) in sorted(components.items(), key=lambda item: -item[1][0]):
            if calls:
                print(f"  {names.get(key, f'{key:08x}'):28} own={own:.4f} total={total:.4f} calls={calls:.1f} suspended={suspended:.1f}")
    if "ticks" in fields:
        ticks = sum(r["ticks"] for r in rows)
        if not ticks:
            raise ValueError("no logic ticks recorded")
        print(f"{ticks:.0f} logic ticks over {len(rows)} presents, {ticks/len(rows):.2f} ticks/frame")
        phases = ("system", "logic", "objects", "qb", "anim", "models", "movement", "rays")
        if "events_ms" in fields:
            phases += ("events", "pose", "rig")
        if "input_ms" in fields:
            phases += ("input",)
        total = 0
        for phase in phases:
            elapsed = sum(r[phase + "_ms"] for r in rows)
            total += elapsed
            print(f"  {phase:10} {elapsed/len(rows):6.2f} ms/frame {elapsed/ticks:6.3f} ms/tick")
        print(f"  simulation {total/len(rows):6.2f} ms/frame {total/ticks:6.3f} ms/tick")
        for key in ("skipped_ms", "drawn_ms"):
            print(f"  {key:10} {statistics.mean(r[key] for r in rows):6.2f} ms/frame")
        if "thread_ms" in fields and all(r["thread_ms"] >= 0 for r in rows):
            wall = statistics.mean(r["pre_ms"] + r["draw_ms"] + r["swap_ms"] for r in rows)
            active = statistics.mean(r["thread_ms"] for r in rows)
            print(f"  main thread CPU {active:.2f} ms of {wall:.2f} ms/frame ({100*active/wall:.1f}%)")
    if legs:
        if probes or "nodraw" in variants:
            import ipad4_stages
            return ipad4_stages.report(rows, legs, variants, probes)
        if variants or len(legs) > 15:
            results = compare_city(rows, legs, variants)
            if "revisit" in variants:
                return shader_run
            if "skin" in variants or "particle" in variants or "discard" in variants or "mip" in variants or "layers" in variants or (city and ("optimized" in variants or "batch" in variants or "resident" in variants or "combined" in variants)):
                if city not in ("BA", "BE", "BO") or city != requested_city:
                    raise ValueError(f"Route {city} does not match launch level {requested_city}")
                if static_batch and "batch" in results:
                    results["static_batch"] = results.pop("batch")
                if "combined" in results or "mip" in results or "discard" in results or "particle" in results or "skin" in results:
                    city += "-reverse" if variants[0] != "baseline" else "-forward"
                if "particle" in results and particle_scale == 4:
                    results["particle_quarter"] = results.pop("particle")
                return city, results
            return None
        measurements = city_summary(rows, legs)
        if memory:
            return staging_summary(requested_city, legs, memory, released, preloads)
        return measurements
    for name, start, end in [("jump", 75, 360), ("foot", 390, 650), ("board", 690, 950)]:
        frames = [r for r in rows if start <= r["tick"] <= end]
        times = [r["pre_ms"] + r["draw_ms"] + r["swap_ms"] for r in frames]
        if len(times) < 2:
            raise ValueError(f"{path}: incomplete {name} segment")
        avg = statistics.mean(times)
        p95 = statistics.quantiles(times, n=20, method="inclusive")[-1]
        print(f"{name:6} {len(frames):3} frames {1000/avg:5.2f} fps {avg:5.2f} ms p95 {p95:5.2f} ms")
        print("  " + " ".join(f"{key}={statistics.mean(r[key] for r in frames):.1f}" for key in fields[4:]))

        if name == "jump":
            # Use relative height so a different starting elevation also works.
            ground = min(r["riderY"] for r in frames)
            for phase, lo, hi in [("ground", 0, 2), ("high", 49, float("inf"))]:
                subset = [r for r in frames if lo <= r["riderY"] - ground < hi]
                if not subset:
                    continue
                ms = statistics.mean(r["pre_ms"] + r["draw_ms"] + r["swap_ms"] for r in subset)
                calls = statistics.mean(r["calls"] for r in subset)
                print(f"  {phase:6} {len(subset):3} frames {1000/ms:5.2f} fps {calls:.1f} calls")

    if gpu_passes:
        print("GPU comparisons at a fixed camera (wall time)")
        for mode in dict.fromkeys(name for name, _ in gpu_passes.values()):
            runs = [m for name, m in gpu_passes.values() if name == mode]
            avg = {key: statistics.mean(m[key] for m in runs) for key in runs[0]}
            print(f"  {mode:12} {avg['ms']:.2f} ms {1000/avg['ms']:.2f} fps ({len(runs)} passes)"
                  f" scale={avg['scale']:.0f}/8 switches={avg['switches']:.1f} effects={avg['effects']:.1f}")
            if mode == "serial":
                print("    " + " ".join(f"{key}={avg[key]:.2f} ms" for key in
                                        ("sceneWait", "postWait", "hudWait", "post", "hud")))
    effects = {}
    for mode, fps in passes.values():
        effects.setdefault(mode, []).append(fps)
    for mode, rates in effects.items():
        # All passes have equal frame counts, so average the frame durations.
        print(f"{mode:8} {statistics.harmonic_mean(rates):5.2f} fps ({len(rates)} passes)")


def paired_suite(runs):
    modes = {key for _, result in runs for key in result if key != "baseline"}
    if len(modes) != 1:
        raise ValueError("Mixed comparison modes")
    mode = modes.pop()
    cities = [city for city, _ in runs]
    if len(set(cities)) != len(cities):
        raise ValueError("Expected distinct maps for the paired suite")
    print(f"Paired suite ({mode}), all timed frames")
    def times(frames):
        return [r["pre_ms"] + r["draw_ms"] + r["swap_ms"] for r in frames]
    def report(name, pairs):
        before, after = [[t for f in group for t in times(f)] for group in zip(*pairs)]
        def detail(ts):
            p95 = sorted(ts)[math.ceil(.95 * len(ts)) - 1]
            return f"{1000/statistics.mean(ts):.2f} fps p95={p95:.2f}ms"
        cpu = [statistics.mean(row["thread_ms"] for section in group for row in section)
               for group in zip(*pairs)]
        deltas = [statistics.mean(times(b))-statistics.mean(times(a)) for a, b in pairs]
        print(f"{name:6} {detail(before)} -> {detail(after)}  faster={sum(d < 0 for d in deltas)}/{len(pairs)}"
              f" median paired delta={statistics.median(deltas):+.2f}ms"
              f" main CPU={cpu[0]:.2f}->{cpu[1]:.2f}ms")
        if mode == "skin":
            def mean_field(key):
                return [statistics.mean(r[key] for leg in group for r in leg) for group in zip(*pairs)]
            wall = mean_field("leg_skin_ms")
            vertices = mean_field("leg_vertices")
            print(f"  skin ms/frame={wall[0]:.4f}->{wall[1]:.4f} "
                  f"vertices/frame={vertices[0]:.1f}->{vertices[1]:.1f} "
                  f"ns/vertex={1e6*wall[0]/vertices[0]:.2f}->{1e6*wall[1]/vertices[1]:.2f}")
        if mode in ("particle", "particle_quarter"):
            # CPU-side interval between markers, not isolated GPU execution.
            index = STAGES.index("particles") * 2
            samples = [[r for leg in group for r in leg if "stage" in r] for group in zip(*pairs)]
            if all(samples):
                wall = [statistics.mean(r["stage"][index] for r in frames) for frames in samples]
                quads = [statistics.mean(r["particleQuads"] for r in frames) for frames in samples]
                print(f"  particle stage wall={wall[0]:.3f}->{wall[1]:.3f} ms "
                      f"quads/frame={quads[0]:.1f}->{quads[1]:.1f}")
    all_pairs = []
    for city, results in runs:
        pairs = [(baseline, results[mode][name]) for name, baseline in results["baseline"].items()]
        report(city, pairs)
        all_pairs.extend(pairs)
    report("Total", all_pairs)
    if mode in ("combined", "mip", "discard", "particle", "particle_quarter", "skin"):
        by_city = {}
        for city, result in runs:
            name, order = city.rsplit("-", 1)
            by_city.setdefault(name, {})[order] = result
        if all(len(group) == 2 for group in by_city.values()):
            paired = []
            outcomes = Counter()
            # A different line through the level can change the draw load.
            # Match both routes on simulation ticks, independent of presentation rate.
            def close_path(a, b):
                def positions(leg):
                    return {int(r["tick"]) % 240: (r["x"], r["z"]) for r in leg}
                x, y = positions(a), positions(b)
                common = x.keys() & y.keys()
                return (len(common) >= 90 and
                        math.sqrt(statistics.mean(math.dist(x[t], y[t])**2 for t in common)) * .0254 <= 1)

            matched = []
            clean = []
            for name, group in by_city.items():
                first, second = group["forward"], group["reverse"]
                if first["baseline"].keys() != second["baseline"].keys():
                    raise ValueError(f"Different routes for {name}")
                pairs = [(first["baseline"][leg] + second["baseline"][leg],
                          first[mode][leg] + second[mode][leg]) for leg in first["baseline"]]
                report(name, pairs)
                paired.extend(pairs)
                for leg in first["baseline"]:
                    runs_for_leg = [(run["baseline"][leg], run[mode][leg]) for run in (first, second)]
                    wins = sum(statistics.mean(times(b)) < statistics.mean(times(a))
                               for a, b in runs_for_leg)
                    outcomes[wins] += 1
                    matched.extend((a, b) for a, b in runs_for_leg if close_path(a, b))
                    if mode in ("mip", "discard", "particle", "particle_quarter", "skin"):
                        if all(continuous_ride(a) and continuous_ride(b) and close_path(a, b)
                               for a, b in runs_for_leg):
                            clean.append(tuple(a + b for a, b in zip(*runs_for_leg)))
                        else:
                            print(f"Excluded from continuous rides: {name} {leg}")
            report("Both orders", paired)
            print(f"Faster twice={outcomes[2]} once={outcomes[1]} neither={outcomes[0]}")
            if matched:
                report("Path RMS <=1m", matched)
            if mode in ("mip", "discard", "particle", "particle_quarter", "skin"):
                if not clean:
                    raise ValueError("No matching continuous rides")
                report("Continuous rides, both orders", clean)
    if mode in ("batch", "static_batch", "resident", "combined"):
        for label, group in zip(("baseline", mode), zip(*all_pairs)):
            frames = [r for leg in group for r in leg]
            merged = statistics.mean(r["merge_rate"] for r in frames)
            layered = statistics.mean(r["layer_rate"] for r in frames)
            copied = statistics.mean(r["copy_rate"] for r in frames)
            calls = statistics.mean(r["calls"] for r in frames)
            print(f"{label} per frame: pre_merge={calls:.2f} merged={merged:.2f} "
                  f"layered={layered:.2f} vertex_bytes={copied:.0f} estimated_calls={calls-merged:.2f}")
    if all({"opaque_ms", "late_ms"} <= frame.keys()
           for pair in all_pairs for leg in pair for frame in leg):
        def world_time(leg):
            return statistics.mean(r["opaque_ms"] + r["late_ms"] for r in leg)
        changes = [world_time(b) - world_time(a) for a, b in all_pairs]
        print(f"world passes median paired delta={statistics.median(changes):+.4f} ms/frame "
              f"faster={sum(d < 0 for d in changes)}/{len(changes)}")
    if all({"ticks", "objects_ms", "qb_ms"} <= frame.keys()
           for pair in all_pairs for leg in pair for frame in leg):
        def per_tick(frames, keys):
            ticks = sum(r["ticks"] for r in frames)
            return sum(r[k] for r in frames for k in keys) / ticks if ticks else None
        for label, keys in (("objects", ("objects_ms",)), ("qb", ("qb_ms",)),
                            ("combined", ("objects_ms", "qb_ms"))):
            values = [(per_tick(a, keys), per_tick(b, keys)) for a, b in all_pairs]
            changes = [b - a for a, b in values if a is not None and b is not None]
            if changes:
                print(f"{label:8} median paired delta={statistics.median(changes):+.4f} ms/tick "
                      f"faster={sum(d < 0 for d in changes)}/{len(changes)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--require-native", action="store_true")
    parser.add_argument("logs", nargs="+")
    args = parser.parse_args()
    runs, shaders, staging = [], [], []
    for path in args.logs:
        try:
            result = summary(path, args.require_native)
            if isinstance(result, dict) and "staging" in result:
                staging.append(result)
            if isinstance(result, tuple) and len(result) == 2 and isinstance(result[0], str):
                runs.append(result)
            if isinstance(result, dict) and "shader_route" in result:
                shaders.append(result)
        except (ValueError, KeyError) as error:
            sys.exit(f"Invalid diagnostic log {path} ({error})")
    if staging:
        staging_suite(staging)
    if len(runs) > 1:
        try:
            paired_suite(runs)
        except ValueError as error:
            sys.exit(f"Invalid paired suite ({error})")
    if len(shaders) > 1:
        import ipad4_shaders
        ipad4_shaders.suite(shaders)
