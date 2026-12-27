"""Summarize algorithm counters from complete --audit BA, BO and BE runs."""
import argparse
from collections import Counter
import math
from pathlib import Path
from statistics import median


def validate(row):
    for series in (("worldMeshes", "treeCandidates"), ("rescued", "rescuedVisible"),
                   ("visible", "rescuedVisible"), ("strips", "layered"),
                   ("strips", "sameTexture", "sameMaterial", "sameLayout", "sameView"),
                   ("modules", "skipped"), ("qbEntries", "qbEarlyWait"),
                   *(("rayQueries", k) for k in ("withCache", "withMovables", "withCallback", "rayHits"))):
        if any(row[left] < row[right] for left, right in zip(series, series[1:])):
            raise ValueError(f"inconsistent counters {series}")
    available = row["treeCandidates"] + row["rescued"]
    if not row["visible"] <= available <= row["worldMeshes"] or min(row.values()) < 0:
        raise ValueError("invalid visibility counts")
    if "replayPasses" in row:
        if row["mismatch"] > row["replayPasses"] or bool(row["replayPasses"]) != bool(row["scanNs"] + row["bitNs"]):
            raise ValueError("invalid replay counters")


def read(path):
    level = city = fields = counters = None
    legs, records, frames = [], {}, {}
    for line in path.read_text().splitlines():
        if line.startswith("diagnostic: THUG2 "):
            level = line.split()[3]
            city = fields = counters = None
            legs, records, frames = [], {}, {}
        elif line.startswith("city map "):
            city = line.split()[2]
        elif line.startswith("city leg "):
            _, _, name, a, b, end = line.split()
            i = len(legs)
            if (int(a), int(b), int(end)) != (360 + 240*i, 540 + 240*i, 3900):
                raise ValueError("unexpected itinerary")
            legs.append(name)
        elif line.startswith("algorithm tick "):
            counters = line.split()[2:]
        elif line.startswith("algorithm "):
            _, key, *values = line.split()
            if int(key) in records or not counters:
                raise ValueError("duplicate or unlabelled sample")
            row = dict(zip(counters, map(int, values), strict=True))
            validate(row)
            records[int(key)] = row
        elif line.startswith("jump tick "):
            fields = line.split()[1:]
        elif line.startswith("jump ") and line.split()[1].isdigit():
            if not fields:
                raise ValueError("unlabelled frame")
            item = dict(zip(fields, map(float, line.split()[1:]), strict=True))
            key = int(item["tick"])
            if key in frames:
                raise ValueError("duplicate frame")
            frames[key] = item
    if city != level or city not in ("BA", "BO", "BE") or len(legs) != 15 or len(set(legs)) != 15:
        raise ValueError("incomplete or inconsistent map")
    if records.keys() != frames.keys() or max(frames, default=0) < 3900:
        raise ValueError("incomplete algorithm trace")
    segments = {}
    for i, name in enumerate(legs):
        start = 360 + 240*i
        selected = [k for k in frames if start <= k < start + 180]
        elapsed = sum(frames[k][f] for k in selected for f in ("pre_ms", "draw_ms", "swap_ms"))
        if not math.isfinite(elapsed) or not 2700 < elapsed < 3300:
            raise ValueError(f"incomplete {city}/{name}")
        counts = Counter()
        for k in selected:
            for audit, trace in (("qbEntries", "qbCalls"), ("rayQueries", "rayCalls")):
                if records[k][audit] != frames[k][trace]:
                    raise ValueError(f"{city}/{name} tick {k}: {audit} differs from {trace}")
            # Direct also includes projected shadows, separate from object strips.
            if records[k]["strips"] > frames[k]["direct"]:
                raise ValueError(f"{city}/{name} tick {k}: more strips than direct draws")
            counts.update(records[k])
            counts["replays"] += int(bool(records[k].get("replayPasses")))
            counts["ticks"] += int(frames[k]["ticks"])
            counts["frames"] += 1
        if not counts["ticks"] or not counts["worldMeshes"] or not counts["entities"]:
            raise ValueError(f"missing engine or world data in {city}/{name}")
        if "replayPasses" in counts and not .22 < counts["replays"]/counts["frames"] < .28:
            raise ValueError(f"incomplete replay coverage in {city}/{name}")
        segments[name] = counts
    return city, segments


def report(title, segments):
    c = sum(segments.values(), Counter())
    print(f"\n{title}  {len(segments)} legs  {c['frames']} frames  {c['ticks']} simulation ticks")
    for unit, names in [
        ("frames", "worldMeshes treeCandidates rescued rescuedVisible visible strips layered sameTexture sameMaterial sameLayout sameView"),
        ("ticks", "tickWalks cleared scanned restarts entities modules skipped qbEntries qbEarlyWait qbStatements rayQueries withCache withMovables withCallback rayHits")
    ]:
        print(f"                       total   per {unit[:-1]}")
        for key in names.split():
            print(f"{key:18} {c[key]:9d}  {c[key]/c[unit]:10.3f}")
    for numerator, denominator in (("treeCandidates","worldMeshes"), ("sameView","strips"),
                                   ("skipped","modules"), ("qbEarlyWait","qbEntries"),
                                   ("withCache","rayQueries"), ("withMovables","rayQueries")):
        if c[denominator]:
            print(f"  {numerator}/{denominator} {100*c[numerator]/c[denominator]:.2f}%")
    print("  Legs with visible meshes recovered outside the tree:",
          ", ".join(name for name, row in segments.items() if row["rescuedVisible"]) or "none")
    if c["replays"]:
        delta = [(row["scanNs"] - row["bitNs"])*1e-6/row["replays"] for row in segments.values()]
        print(f"  Replay {c['replays']} sampled frames, {c['replayPasses']} passes, "
              f"{c['mismatch']} mismatched index lists")
        for key in ("scanNs", "bitNs"):
            print(f"  {key:8} {c[key]*1e-6/c['replays']:.4f} ms/sampled frame")
        print(f"  Mean saving {(c['scanNs']-c['bitNs'])*1e-6/c['replays']:.4f} ms/sampled frame, "
              f"median per-leg saving {median(delta):.4f} ms, faster on "
              f"{sum(x > 0 for x in delta)}/{len(delta)} legs")
        print("  Isolated enumeration only. Excludes mover tracking, culling and drawing.")


def main(paths):
    cities = {}
    for path in paths:
        city, segments = read(path)
        if city in cities:
            raise ValueError(f"duplicate map {city}")
        cities[city] = segments
        report(city, segments)
    if len(cities) > 1:
        if len({bool(row["replays"]) for group in cities.values() for row in group.values()}) != 1:
            raise ValueError("mixed replay and counter-only runs")
        report("Pooled", {f"{city}/{name}": c for city, group in cities.items() for name, c in group.items()})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    try:
        main(parser.parse_args().logs)
    except (ValueError, KeyError) as error:
        parser.error(str(error))
