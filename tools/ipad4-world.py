"""Profile the iPad render thread between draw_world and the particle pass."""
import argparse
from dataclasses import dataclass
import math
from pathlib import Path
from statistics import mean, median

STAGES = "other pass visibility geometry object material skin state layers image upload drawStatic drawDirect drawLayer fallback tree order".split()
GROUPS = {
    "drawElements": ("drawStatic", "drawDirect", "drawLayer"),
    "GLES setup": ("state", "layers", "image"),
    "mesh preparation": ("geometry", "object", "skin", "material"),
    "pass/visibility": ("visibility", "pass", "tree", "order"),
    "upload": ("upload",),
    "fallback/other": ("fallback", "other"),
}


@dataclass
class Frame:
    leg: str
    tick: int
    world: float
    wall: float
    cpu: float
    profile: dict
    phase: tuple
    counters: dict


def read(path, baseline=False, *, skip_bad_profiles=False, excluded=None, short_effects=False, effect_ticks=False):
    count, length, warm = (9,160,40) if short_effects else (15,240,60)
    finish = 300+length*count
    phases, profiles, legs, frames = {}, {}, [], []
    city = launch = fields = stages = None
    for line in path.read_text().splitlines():
        if line.startswith("diagnostic: THUG2 "):
            launch = line.split()[3]
            phases, profiles, legs, frames = {}, {}, [], []
            city = fields = stages = None
        elif line.startswith("city map "):
            city = line.split()[2]
        elif line.startswith("city leg "):
            _, _, name, a, b, end = line.split()
            i = len(legs)
            if (int(a), int(b), int(end)) != (300+warm+length*i, 300+length*(i+1), finish):
                raise ValueError(f"{path}: unexpected route timing")
            legs.append(name)
        elif line.startswith("worldprofile tick "):
            stages = line.split()[2:]
            if stages not in (STAGES, STAGES[:-2]):
                raise ValueError("unexpected stage names")
        elif line.startswith("worldprofile "):
            _, t, *values = line.split()
            if int(t) in profiles:
                raise ValueError("duplicate profile")
            data = {k: (float(ms), int(n)) for k, ms, n in zip(stages, values[::2], values[1::2], strict=True)}
            for key in STAGES[len(stages):]:
                data[key] = (0.,0)
            if any(not math.isfinite(ms) or ms < 0 or n < 0 for ms, n in data.values()):
                raise ValueError("invalid stage time or count")
            profiles[int(t)] = data
        elif line.startswith("phase "):
            _, tick, *values = line.split()
            phases[int(tick)] = tuple(map(float, values[::2]))
        elif line.startswith("jump tick "):
            fields = line.split()[1:]
        elif line.startswith("jump ") and line.split()[1].isdigit():
            row = dict(zip(fields, map(float, line.split()[1:]), strict=True))
            tick = int(row["tick"])
            if not 300 <= tick < finish or (tick-300)%length < warm:
                continue
            phase = phases[tick]
            if len(phase) != 7 or not all(math.isfinite(x) and x >= 0 for x in phase):
                raise ValueError(f"invalid phase data at tick {tick}")
            world = phase[1]
            wall = sum(row[k] for k in ("pre_ms", "draw_ms", "swap_ms"))
            data = profiles.get(tick, {})
            if data and abs(sum(ms for ms, _ in data.values()) - world) > .25:
                if skip_bad_profiles:
                    print(f"{path}: excluding tick {tick} (stage sum mismatch)")
                    continue
                raise ValueError(f"stage sum mismatch at tick {tick}")
            if not all(math.isfinite(t) and t >= 0 for t in (world, wall, row["thread_ms"])):
                raise ValueError(f"{path}: invalid timing at tick {tick}")
            frames.append(Frame(f"{launch}/{legs[(tick-300)//length]}", tick, world, wall, row["thread_ms"], data, phase, row))
    if baseline and city is None:
        city = launch
    if launch != city or city not in ("BA", "BO", "BE", "DJ", "SE") or len(set(legs)) != count or len(legs) != count or max(phases, default=0) < finish:
        raise ValueError(f"{path}: incomplete route")
    for leg in legs:
        segment = [r for r in frames if r.leg == f"{city}/{leg}"]
        fraction = sum(bool(r.profile) for r in segment)/max(1, len(segment))
        duration = sum(r.wall for r in segment)
        covered = (length-warm)*15 < duration < (length-warm)*55/3
        if effect_ticks:
            # At the five-step simulation cap, 180 game ticks can take far longer than 3 s.
            # Check the measured interval and reject any gaps in the frame stream.
            covered = bool(segment) and duration > 0 and (
                abs(sum(r.counters["steps"] for r in segment)-(length-warm)) <= 5
                and all(b.tick-a.tick == b.counters["steps"] for a,b in zip(segment,segment[1:])))
        if not covered or not (fraction == 0 if baseline else .22 < fraction < .28):
            if excluded is None:
                raise ValueError(f"{path}: invalid coverage at {leg}")
            excluded.add(f"{city}/{leg}")
    return city, frames


def frame_budget(control):
    """Keep the per-draw instrumentation out of the frame distribution."""
    ranked = sorted(control, key=lambda r: r.wall)
    slow = ranked[math.ceil(.95 * len(ranked))-1:]
    print(f"Normal frames fps={1000/mean(r.wall for r in control):.2f} "
          f"p50={median(r.wall for r in control):.2f} p95={slow[0].wall:.2f} "
          f"over20ms={sum(r.wall > 20 for r in control)/len(control):.1%}")
    print("Elapsed ms per frame       mean   slowest 5%")
    def show(name, value):
        print(f"{name:25} {mean(map(value, control)):6.3f} {mean(map(value, slow)):9.3f}")
    for i, stage in enumerate(("before_world", "world", "particles", "after_particles",
                               "post", "hud_and_setup", "swap_call")):
        show(stage, lambda r: r.phase[i])
    show("whole frame", lambda r: r.wall)
    show("main thread CPU", lambda r: r.cpu)
    print("Counters and nested timers, not additive to stages")
    for key in ("pace_ms", "logic_ms", "objects_ms", "qb_ms", "anim_ms", "pose_ms", "rig_ms",
                "rays_ms", "movement_ms", "models_ms", "ticks", "skips", "calls", "sprites", "particleQuads"):
        if key in control[0].counters:
            show(key, lambda r: r.counters[key])
    legs = {r.leg for r in control}
    for cost, leg in sorted(((mean(r.wall for r in control if r.leg == leg), leg)
                             for leg in legs), reverse=True)[:4]:
        print(f"Slow section {leg} {cost:.2f} ms {1000/cost:.2f} fps")
    # A long interval can include a second simulation tick after a skipped draw.
    # Require adjacent ticks so a detailed frame or a cut can't become the predecessor.
    pairs = [(a,b) for a,b in zip(control, control[1:])
             if a.leg == b.leg and b.tick - a.tick == b.counters["steps"]]
    print(f"Multiple ticks in slowest 5%: {sum(r.counters['ticks'] > 1 for r in slow)}/{len(slow)}")
    for label, group in (("single tick", [b for a,b in pairs if b.counters["ticks"] == 1]),
                         ("before single", [a for a,b in pairs if b.counters["ticks"] == 1]),
                         ("before multi", [a for a,b in pairs if b.counters["ticks"] > 1]),
                         ("multi tick", [b for a,b in pairs if b.counters["ticks"] > 1])):
        if group:
            print(f"{label:14} n={len(group)} wall={mean(r.wall for r in group):.2f} "
                  f"cpu={mean(r.cpu for r in group):.2f} pace={mean(r.counters['pace_ms'] for r in group):.2f} "
                  f"calls={mean(r.counters['calls'] for r in group):.1f} "
                  f"stages={' '.join(f'{mean(col):.2f}' for col in zip(*(r.phase for r in group)))}")


def report(city, frames):
    measured = [r for r in frames if r.profile]
    control = [r for r in frames if not r.profile]
    print(f"\n{city}  {len(measured)} detailed frames / {len(frames)} timed frames")
    frame_budget(control)
    for name, group in (("normal", control), ("instrumented", measured)):
        print(f"{name:14} world {mean(r.world for r in group):.3f} ms  "
              f"frame {mean(r.wall for r in group):.3f} ms  main CPU {mean(r.cpu for r in group):.3f} ms")
    gaps = []
    for i, r in enumerate(frames[1:-1], 1):
        a,b = frames[i-1],frames[i+1]
        if r.profile and a.leg == r.leg == b.leg and not a.profile and not b.profile:
            gaps.append(r.world - (a.world+b.world)/2)
    print(f"Detailed minus adjacent world frames  mean {mean(gaps):+.3f} ms  median {median(gaps):+.3f} ms")
    slow = sorted(measured, key=lambda r:r.world, reverse=True)[:math.ceil(len(measured)/10)]
    print("Exclusive wall time in ms/frame, slow = slowest 10% of sampled world stages")
    print("stage                 mean    slow   calls/frame    us/call")
    def cost(keys, group):
        return mean(sum(r.profile[k][0] for k in keys) for r in group)
    light = not any(r.profile["pass"][1] for r in measured)
    if light:
        print("Light mode. Other includes all uninstrumented work.")
    for k in STAGES:
        if not any(r.profile[k][1] for r in measured):
            continue
        avg = cost([k], measured)
        calls = mean(r.profile[k][1] for r in measured)
        per = f"{1000*avg/calls:9.2f}" if calls and k != "other" else "        -"
        print(f"{k:20} {avg:5.3f}  {cost([k], slow):6.3f}   {calls:9.2f}  {per}")
    for name, keys in GROUPS.items():
        if light and name not in ("drawElements", "pass/visibility"):
            continue
        print(f"{name:20} {cost(keys, measured):5.3f}  {cost(keys, slow):6.3f}")
    draws = GROUPS["drawElements"]
    preceding = [a for a,b in zip(frames, frames[1:]) if a.profile and a.leg == b.leg
                 and b.tick - a.tick == b.counters["steps"] and b.counters["skips"] > 0]
    if preceding:
        print(f"Sampled world before a skipped draw ({len(preceding)} frames)")
        for key in (*draws, "material", "geometry", "state", "layers", "other"):
            print(f"{key:14} {cost([key], preceding):.3f} ms "
                  f"{mean(r.profile[key][1] for r in preceding):.1f} calls")
    for label, sample in (("all", measured), ("slow", slow)):
        calls = mean(sum(r.profile[k][1] for k in draws) for r in sample)
        print(f"{label} native indexed draws {calls:.1f}/frame, {1000*cost(draws, sample)/calls:.2f} us/call")
    print("Longest sampled world stages. CPU and frame columns cover the whole frame.")
    for r in slow[:3]:
        top = max(r.profile, key=lambda k: r.profile[k][0])
        print(f"{r.leg} tick={r.tick} world={r.world:.2f} frame={r.wall:.2f} "
              f"CPU={r.cpu:.2f} largest={top} {r.profile[top][0]:.2f} ms")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", action="store_true", help="Use 15-section routes without world timers")
    parser.add_argument("logs", nargs="+", type=Path)
    runs = {}
    args = parser.parse_args()
    for path in args.logs:
        city, frames = read(path, args.baseline)
        if city in runs:
            parser.error(f"duplicate {city}")
        runs[city] = frames
        if args.baseline:
            print(city)
            frame_budget(frames)
        else:
            report(city, frames)
    if len(runs) > 1:
        if not args.baseline and len({bool(r.profile["pass"][1]) for route in runs.values() for r in route if r.profile}) != 1:
            parser.error("mixed profiling modes")
        pooled = [frame for route in runs.values() for frame in route]
        if args.baseline:
            print("Pooled")
            frame_budget(pooled)
        else:
            report("Pooled", pooled)
