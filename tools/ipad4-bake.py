"""Compare city routes against pass 0 proxies or real texture packs (--actual)."""
from pathlib import Path
from statistics import mean, median
import math
import runpy
import sys

ROOT = Path(__file__).parent
read_world = runpy.run_path(str(ROOT / "ipad4-world.py"))["read"]
read_residency = runpy.run_path(str(ROOT / "ipad4-residency.py"))["read"]
KINDS = "single late dynamic animated reflection state layout alpha shared small large changed migrated".split()


def read(path, mode):
    city, frames = read_world(path, skip_bad_profiles=True)
    read_residency(path)
    data = {}
    for line in path.read_text().splitlines():
        if line.startswith("bake "):
            tick, *values = map(int, line.split()[1:])
            if tick in data or min(values) < 0:
                raise ValueError(f"{path}: invalid bake tick {tick}")
            data[tick] = dict(zip(KINDS, values, strict=True))
    for f in frames:
        c = data[f.tick]
        eligible = c["shared"] + c["small"] + (c["large"] if mode in ("wide", "baked") else 0)
        if c["migrated"] != (eligible if mode != "count" else 0):
            raise ValueError(f"{path}: inconsistent proxy count at {f.tick}")
        f.bake = c
    return city, frames


def summarize(rows, wide=False):
    plain = [f for f in rows if not f.profile]
    detail = [f for f in rows if f.profile]
    times = sorted(f.wall for f in plain)
    slow = sorted(f.world for f in plain)[-math.ceil(.1*len(plain)):]
    stats = {k: mean(f.bake[k] for f in rows) for k in KINDS}
    multi = sum(stats[k] for k in KINDS[1:-1])
    eligible = stats['shared'] + stats['small'] + (stats['large'] if wide else 0)
    print(f"{len(rows)} frames, {len(detail)} detailed, {multi:.2f} multi-layer world submissions/frame, "
          f"{eligible:.2f} candidates ({eligible/max(multi,1):.2%})")
    print("  " + " ".join(f"{k}={v:.2f}" for k,v in stats.items()))
    print("  draw calls (detailed): " + " ".join(
        f"{k}={mean(f.profile[k][1] for f in detail):.2f}" for k in ('drawStatic','drawDirect','drawLayer')))
    print(f"  FPS={1000/mean(f.wall for f in rows):.3f} plain_ms={mean(times):.3f} "
          f"p95={times[math.ceil(.95*len(times))-1]:.3f} world={mean(f.world for f in plain):.3f} "
          f"slow_world={mean(slow):.3f} CPU={mean(f.cpu for f in plain):.3f} "
          f"skips={sum(f.counters['skips'] for f in rows):.0f}")
    print("  detail_ms " + " ".join(f"{k}={mean(f.profile[k][0] for f in detail):.3f}"
          for k in ('drawStatic','drawLayer','layers','state','geometry','material')))
    return mean(f.profile['drawLayer'][1] for f in detail), mean(f.world for f in plain), mean(slow)


def compare(city, a, b, mode):
    print(city, 'count')
    x = summarize(a, mode in ("wide", "baked"))
    print(city, mode)
    y = summarize(b, mode in ("wide", "baked"))
    def legs(rows):
        return {k: mean(f.world for f in rows if f.leg == k and not f.profile) for k in {f.leg for f in rows}}
    before, after = legs(a), legs(b)
    if before.keys() != after.keys():
        raise ValueError("unmatched route segments")
    saved = [before[k]-after[k] for k in before]
    print(f"  drawLayer reduction={1-y[0]/x[0]:.2%}, world saved={x[1]-y[1]:.3f} ms, "
          f"slowest 10% saved={x[2]-y[2]:.3f} ms, faster {sum(v>0 for v in saved)}/{len(saved)}, "
          f"median per-leg saving={median(saved):.3f} ms")


if __name__ == '__main__':
    actual = '--actual' in sys.argv
    prefix = 'actual' if actual else 'bake'
    variant = 'baked' if actual else 'wide' if '--wide' in sys.argv else 'proxy'
    cities = [arg for arg in sys.argv[1:] if arg not in ('--wide', '--actual')] or ['BE','BA','BO']
    groups = {'count': [], variant: []}
    for city in cities:
        pair = []
        for mode, combined in groups.items():
            path = Path(f'out/ipad4/{prefix}-{city}-{mode}.log')
            name, frames = read(path, mode)
            if actual:
                lines = path.read_text().splitlines()
                mem = [dict(x.split('=', 1) for x in line.split()[1:]) for line in lines
                       if line.startswith('stage_memory ')]
                if len(mem) != 15 or any('baked upload GL=' in line for line in lines):
                    raise ValueError(f"{path}: incomplete memory data or GL error")
                if mode == 'baked' and not any(f.bake['migrated'] for f in frames):
                    raise ValueError(f"{path}: no baked draws")
                for key in ('footprint', 'resident'):
                    values = [int(row[key])/2**20 for row in mem]
                    print(f"{city} {mode} {key} MiB mean={mean(values):.2f} max={max(values):.2f}")
            if city != name:
                raise ValueError("incorrect map")
            combined.extend(frames)
            pair.append(frames)
        compare(city,*pair,variant)
    if len(cities) > 1:
        compare("Overall",*groups.values(),variant)
