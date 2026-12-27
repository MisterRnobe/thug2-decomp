"""Join a thug2-os trace to the same launch's unbuffered city log."""
import argparse
import statistics as stats
from pathlib import Path


def load(os_log, game):
    lines = os_log.read_text().splitlines()
    fields = lines[0].split()
    samples = [dict(zip(fields, map(float, line.split()), strict=True)) for line in lines[1:]]
    # File size is read at the end of the poll. Scheduling delays can be
    # substantial on the two-core device, especially under full CPU load.
    for s in samples:
        s["seconds"] += s["read_ms"] / 1000
    # File size resets at launch. A sampler can span the start of the next
    # map as well. Prefer the run ending at the saved log's exact byte count.
    cuts = [i for i in range(1, len(samples)) if samples[i]["log_bytes"] < samples[i-1]["log_bytes"]]
    if cuts:
        launches = [samples[a:b] for a, b in zip(cuts, cuts[1:] + [len(samples)])]
        matches = [run for run in launches if run[-1]["log_bytes"] == game.stat().st_size]
        if len(launches) > 1 and len(matches) != 1:
            raise ValueError("Cannot uniquely match the game log to an OS sampling interval")
        samples = matches[0] if matches else launches[-1]
    legs, frames, draws = [], [], []
    offset = 0
    variants, applied = [], []
    for raw in game.read_bytes().splitlines(keepends=True):
        offset += len(raw)
        parts = raw.split()
        if raw.startswith(b"city variant "):
            variants.append(parts[2].decode())
        elif raw.startswith(b"overlay applied "):
            applied.append(parts[2:])
        elif raw.startswith(b"city leg "):
            name, a, b = parts[2:5]
            marker = next((s for s in samples if s["log_bytes"] >= offset), None)
            if marker is None:
                raise ValueError(f"Missing OS marker for {name} at byte {offset}")
            legs.append((name.decode(), int(a), int(b), marker["seconds"]))
        elif raw.startswith(b"jump tick "):
            columns = parts[1:]
        elif raw.startswith(b"jump ") and parts[1].isdigit():
            row = dict(zip(columns, map(float, parts[1:]), strict=True))
            frames.append((row[b"tick"], sum(row[k] for k in (b"pre_ms", b"draw_ms", b"swap_ms")), row[b"thread_ms"]))
        elif raw.startswith(b"longgl ") and parts[3] == b"glDrawElements":
            draws.append((int(parts[1]), float(parts[4])))
    if not legs or len(legs) % 15 or not frames or frames[-1][0] < legs[-1][2]:
        raise ValueError("Incomplete city route")
    if any(v in variants for v in ("cached", "stream", "batch", "layers", "optimized")):
        mode = next((v for v in ("cached", "stream", "batch", "layers", "optimized") if v in variants), None)
        if len(legs) != 30 or variants != ["baseline", mode] * 15 or [r[0] for r in legs[:15]] != [r[0] for r in legs[15:]]:
            raise ValueError("Incomplete state comparison")
    if "revisit" in variants:
        import ipad4_shaders
        ipad4_shaders.validate_route(legs, variants)
    if "nodraw" in variants:
        import ipad4_stages
        ipad4_stages.validate_route(legs, variants)
    elif "noop" in variants and (variants != ["baseline", "noop"] * 15 or len(legs) != 30 or
                               [leg[0] for leg in legs[:15]] != [leg[0] for leg in legs[15:]]):
        raise ValueError("Incomplete no-op comparison")
    if "hidden" in variants or "gles" in variants:
        alt = "gles" if "gles" in variants else "hidden"
        if len(legs) != 30 or variants != ["baseline", alt] * 15:
            raise ValueError("Unexpected overlay sequence")
        if applied != [[b"hidden=1", b"attached=1"], [b"hidden=0", b"attached=1"]] * 15:
            raise ValueError("Missing or detached UIKit overlay")
        if [x[0] for x in legs[:15]] != [x[0] for x in legs[15:]]:
            raise ValueError("Unpaired route")
    return samples, legs, frames, draws, variants


def report(samples, legs, frames, draws, variants):
    # The marker follows a camera cut. Skip the first second, and only use
    # whole polling intervals. SGX readings describe the preceding interval.
    intervals = []
    for prev, cur in zip(samples, samples[1:]):
        dt = cur["seconds"] - prev["seconds"]
        ticks = [cur[k]-prev[k] for k in ("user", "system", "idle", "nice")]
        if dt <= 0 or min(ticks) < 0 or not sum(ticks):
            continue
        if 0 <= prev.get("board_s", -1) <= cur.get("board_s", -1):
            cur["board"] = 100 * (cur["board_s"] - prev["board_s"]) / dt
        intervals.append((prev["seconds"], cur["seconds"], dt,
                          100*(1-ticks[2]/sum(ticks)), cur))
    alt = next((mode for mode in ("noop", "gles", "hidden") if mode in variants), None)
    stages = any(v in variants for v in ("nodraw", "revisit", "cached", "stream", "batch", "layers", "optimized"))
    modes = {v: [] for v in variants} if stages else {"baseline": [], alt: []}
    print("Segment           FPS CPU% GPU% Render% Tile% main_ms Board% draw>=1ms/frame pressure OS_sec")
    def combined(label, group):
        show(label, [r for os, _, _ in group for r in os],
             [f for _, game, _ in group for f in game], sum(x[2] for x in group) if draws else None)
    by_location = {}
    for start in range(0, len(legs), 15):
        group = []
        for i in range(start, start+15):
            name, a, b, marker = legs[i]
            duration = (b-a)/60
            end = marker + 1 + duration
            if i+1 < len(legs):
                end = min(end, legs[i+1][3])
            # File growth is detected up to one poll after a cut.
            if stages:
                end -= 0.4
            os = [r for r in intervals if marker+1 <= r[0] and r[1] <= end]
            game = [r for r in frames if a <= r[0] < b]
            if not game or not os:
                raise ValueError(f"Insufficient coverage for {name}")
            if sum(r[2] for r in os) < duration * .6 or max(r[2] for r in os) > 1:
                print(f"Warning: coarse sampling for {name}")
            draw = sum(ms for tick, ms in draws if a <= tick < b) if draws else None
            label = name
            if stages:
                modes[variants[i]].append((os, game, draw))
                by_location.setdefault(name, {})[variants[i]] = (os, game, draw)
                label += " " + variants[i]
            elif alt:
                modes[variants[i]].append((os, game, draw))
                label += {"hidden": " off", "gles": " GLES", "noop": " noop",
                          "baseline": " GPU" if alt == "noop" else " UI"}[variants[i]]
            show(label, os, game, draw)
            group.append((os, game, draw))
        combined(f"Lap {1+start//15}", group)
    if stages:
        for mode, group in modes.items():
            combined(mode, group)
        # Sensitivity check only. High CPU usage can itself be caused by
        # the renderer, so always retain the full comparison above.
        if len(modes) == 2 and "baseline" in modes:
            pairs = [pair for pair in by_location.values()
                     if pair.keys() == modes.keys() and
                     all(cpu_percent(os) <= 85 for os, _, _ in pair.values())]
            print(f"Both legs at or below 85% system CPU: {len(pairs)}/{len(by_location)} pairs")
            if pairs:
                for mode in sorted(modes):
                    combined(mode + " <=85%", [pair[mode] for pair in pairs])
    elif alt:
        combined("GPU" if alt == "noop" else "UIKit", modes["baseline"])
        combined({"gles": "GLES", "noop": "No-op", "hidden": "Overlay off"}[alt], modes[alt])
        if alt == "noop":
            polls = [r[4] for section, _, _ in modes[alt] for r in section]
            print(f"No-op samples with zero GPU activity: {sum(p['gpu'] == 0 for p in polls)}/{len(polls)}")
    print(f"Poll median {stats.median(r[2] for r in intervals):.3f}s, "
          f"read median {stats.median(s['read_ms'] for s in samples):.2f}ms, "
          f"max {max(s['read_ms'] for s in samples):.2f}ms")


def cpu_percent(os):
    return sum(r[2]*r[3] for r in os) / sum(r[2] for r in os)


def show(name, os, game, draw):
    dt = sum(r[2] for r in os)
    cpu = cpu_percent(os)
    def average(key):
        if any(r[4][key] < 0 for r in os):
            raise ValueError(f"No {key} counter")
        return sum(r[2]*r[4][key] for r in os)/dt
    pressure = ",".join(str(int(v)) for v in sorted({r[4]["thermal"] for r in os}))
    board = f"{average('board'):6.1f}" if all("board" in r[4] for r in os) else "   n/a"
    long_draw = f"{draw/len(game):15.2f}" if draw is not None else "            n/a"
    print(f"{name:15} {1000/stats.mean(f[1] for f in game):5.2f} {cpu:4.1f} "
          f"{average('gpu'):4.1f} {average('renderer'):7.1f} {average('tiler'):5.1f} "
          f"{stats.mean(f[2] for f in game):7.2f} {board} {long_draw} {pressure:>8} {dt:6.1f}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("os_log", type=Path)
    parser.add_argument("game", type=Path)
    args = parser.parse_args()
    report(*load(args.os_log, args.game))
