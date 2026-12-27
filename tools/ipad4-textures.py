"""Summarize first-lap texture costs from iPad route logs."""
import argparse
from collections import defaultdict
from dataclasses import dataclass
import math
from pathlib import Path
import statistics

DXT = {int.from_bytes(f"DXT{i}".encode(), "little"): f"DXT{i}" for i in (1, 3, 5)}
MODES = ("scalar", "neon", "preload")


@dataclass
class Texture:
    tick: int
    fmt: int
    width: int
    height: int
    neon: int
    preloaded: int
    decode: float
    opacity: float
    upload: float

    @property
    def pixels(self):
        return self.width * self.height


def read(path):
    events, legs, frames, preload = [], [], {}, []
    mode = city = level = None
    fields = []
    for line in path.read_text().splitlines():
        if line.startswith("diagnostic: THUG2 "):
            level = line.split()[3]
            events, legs, frames, preload = [], [], {}, []
            mode = city = None
        elif line.startswith("city map "):
            city = line.split()[2]
        elif line.startswith("texture mode "):
            mode = line.split()[2]
        elif line.startswith("city leg "):
            _, _, name, a, b, last = line.split()
            if int(last) != 3900:
                raise ValueError("unexpected route duration")
            legs.append((name, int(a), int(b)))
        elif line.startswith("texpreload "):
            data = dict(v.split("=") for v in line.split()[1:])
            if int(data["GL"], 16) or float(data["ms"]) < 0 or not math.isfinite(float(data["ms"])):
                raise ValueError("invalid preload")
            preload.append(data)
        elif line.startswith("texdecode "):
            v = line.split()[1:]
            e = Texture(*map(int, v[:6]), *map(float, v[6:]))
            if (not all(math.isfinite(x) and x >= 0 for x in (e.decode, e.opacity, e.upload)) or
                    e.neon not in (0, 1) or e.preloaded not in (0, 1) or min(e.width,e.height) < 1 or e.tick < 0):
                raise ValueError("invalid texture event")
            if e.neon and (e.fmt not in DXT or e.width%4 or e.height%4):
                raise ValueError("invalid NEON layout")
            events.append(e)
        elif line.startswith("jump tick "):
            fields = line.split()[1:]
        elif line.startswith("jump ") and line.split()[1].isdigit():
            row = dict(zip(fields, map(float, line.split()[1:]), strict=True))
            ms = row["pre_ms"] + row["draw_ms"] + row["swap_ms"]
            if not math.isfinite(ms) or ms <= 0 or row["tick"] in frames:
                raise ValueError("invalid or duplicate frame")
            frames[row["tick"]] = ms
    if mode not in MODES or city not in ("BE","BA","BO") or level != city:
        raise ValueError("missing or inconsistent map and mode")
    if (len(legs) != 15 or len({leg[0] for leg in legs}) != 15 or max(frames, default=0) < 3900 or
            any((a,b) != (360+240*i,540+240*i) for i, (_,a,b) in enumerate(legs))):
        raise ValueError("incomplete texture route")
    dxt = [e for e in events if e.fmt in DXT]
    if not dxt or any(e.neon for e in dxt) != (mode != "scalar"):
        raise ValueError("unexpected decoder selection")
    loaded = [e for e in events if e.preloaded]
    if bool(loaded) != (mode == "preload") or bool(preload) != bool(loaded):
        raise ValueError("unexpected preload mode")
    if (sum(int(v["uploaded"]) for v in preload) != len(loaded) or
            sum(int(v["bytes"]) for v in preload) != sum(4*e.pixels for e in loaded)):
        raise ValueError("inconsistent preload totals")
    return city, mode, dxt, legs, frames, preload


def costs(events):
    pixels = sum(e.pixels for e in events)
    ms = sum(e.decode for e in events)
    ns = ms*1e6/pixels if pixels else 0
    return (f"{len(events):4} images {pixels:8} pixels {ns:5.2f} ns/px "
            f"decode={ms:7.2f} opacity={sum(e.opacity for e in events):6.2f} "
            f"upload={sum(e.upload for e in events):7.2f} ms")


def rates(times):
    ordered = sorted(times)
    return (f"{1000/statistics.mean(times):5.2f} FPS "
            f"p95={ordered[math.ceil(.95*len(times))-1]:5.2f}ms "
            f"p99={ordered[math.ceil(.99*len(times))-1]:5.2f}ms")


def cut_peaks(run):
    _, _, _, legs, frames, _ = run
    peaks = {}
    for name, start, _ in legs:
        cut = [ms for tick, ms in frames.items() if start-60 <= tick < start]
        if not cut:
            raise ValueError(f"missing camera cut {name}")
        peaks[name] = max(cut)
    return peaks


def report(run):
    city, mode, events, legs, frames, preload = run
    route = [e for e in events if 300 <= e.tick < 3900]
    by_tick = defaultdict(list)
    for e in route:
        by_tick[e.tick].append(e)
    print(f"{city} {mode} accelerated={sum(e.neon for e in events)}/{len(events)}")
    for fmt, name in DXT.items():
        subset = [e for e in events if e.fmt == fmt]
        if subset:
            print(f"  {name}      {costs(subset)}")
    if preload:
        print(f"  Preload {sum(float(v['ms']) for v in preload):.2f}ms "
              f"{sum(int(v['bytes']) for v in preload)/1048576:.2f} MiB RGBA "
              f"skipped={sum(int(v['skipped']) for v in preload)}")
    print("  All       " + costs(events))
    print("  Route     " + costs(route))
    print("  Timed     " + costs([e for e in route if (e.tick-300)%240 >= 60]))
    elapsed = {}
    for name, start, end in legs:
        segment = [ms for tick, ms in frames.items() if start <= tick < end]
        if not segment or not .9 < sum(segment)/3000 < 1.1:
            raise ValueError(f"incomplete section {name}")
        elapsed[name] = segment
    full = {k:v for k,v in frames.items() if 300 <= k < 3900}
    def decode_ms(t):
        return sum(e.decode for e in by_tick.get(t, []))
    for label, tick in (("slowest", max(full, key=full.get)), ("max decode", max(full, key=decode_ms))):
        name = legs[int((tick-300)//240)][0]
        phase = "cut" if (tick-300)%240 < 60 else "timed"
        print(f"  {label} {name} {phase} tick={int(tick)} frame={full[tick]:.2f}ms " + costs(by_tick[tick]))
    print("  " + rates([ms for group in elapsed.values() for ms in group]))
    return elapsed


def main(paths):
    results = defaultdict(dict)
    peaks = defaultdict(dict)
    for path in paths:
        run = read(path)
        city, mode = run[:2]
        if city in results[mode]:
            raise ValueError(f"duplicate {city} {mode}")
        results[mode][city] = report(run)
        peaks[mode][city] = cut_peaks(run)
    if len(results) < 2:
        return
    shared = set.intersection(*(set(r) for r in results.values()))
    if not shared:
        raise ValueError("no common maps")
    print("Pooled timed frames on " + ", ".join(sorted(shared)))
    groups = {}
    for mode in MODES:
        if mode not in results:
            continue
        groups[mode] = {(city, name): ts for city in sorted(shared) for name, ts in results[mode][city].items()}
        print(f"  {mode:8} " + rates([ms for ts in groups[mode].values() for ms in ts]))
        cuts = [ms for city in shared for ms in peaks[mode][city].values()]
        print(f"    {len(cuts)} cut peaks median={statistics.median(cuts):.2f}ms "
              f"max={max(cuts):.2f}ms over 50ms={sum(ms > 50 for ms in cuts)}")
    for before, after in (("scalar","neon"), ("neon","preload"), ("scalar","preload")):
        if before in groups and after in groups:
            if groups[before].keys() != groups[after].keys():
                raise ValueError("different locations")
            deltas = [statistics.mean(groups[after][key])-statistics.mean(ts) for key,ts in groups[before].items()]
            print(f"  {before} -> {after}: faster on {sum(t < 0 for t in deltas)}/{len(deltas)}, "
                  f"median delta={statistics.median(deltas):+.2f}ms")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    try:
        main(parser.parse_args().logs)
    except (TypeError, ValueError, IndexError, KeyError) as error:
        parser.error(str(error))
