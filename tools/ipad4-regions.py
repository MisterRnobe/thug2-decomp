"""Measure the draw count bounds of 32 m cells on static triangle pages."""
from pathlib import Path
from statistics import mean
import runpy
import sys

route = runpy.run_path(str(Path(__file__).with_name('ipad4-order.py')))['route']


def load(city):
    path = Path(f'out/ipad4/region-{city}-probe.log')
    frames = route(city, path=path)
    samples = {}
    for line in path.read_text().splitlines():
        if line.startswith('regional '):
            tick, measured, adjacent, regional, splits = map(int, line.split()[1:])
            if tick in samples or not 0 <= regional <= adjacent or splits < 0:
                raise ValueError(f"{path}: invalid region counts at tick {tick}")
            samples[tick] = measured, adjacent, regional, splits
        elif line.startswith('frame ') and 'GL=' in line and 'GL=0' not in line.split():
            raise ValueError(line)
    for f in frames:
        measured, adjacent, regional, splits = samples[f.tick]
        if measured != f.order[1] or adjacent > max(0, f.order[0]-1) or regional > max(0, measured-1):
            raise ValueError(f"{path}: inconsistent draws at tick {f.tick}")
        f.region = adjacent, regional, splits
    return frames


def report(city, frames):
    detail = [f for f in frames if f.profile]
    calls = mean(sum(f.profile[k][1] for k in ('drawStatic','drawLayer','drawDirect')) for f in detail)
    plain = sorted((f for f in frames if not f.profile), key=lambda f: f.world)
    slow = plain[-max(1,len(plain)//10):]
    print(f"{city} frames={len(frames)} page={mean(f.order[0] for f in frames):.3f} "
          f"eligible={mean(f.order[1] for f in frames):.3f}")
    for label, rows in [('all',frames), ('slowest world decile',slow), ('detailed',detail)]:
        ceiling, saved, cuts = map(mean, zip(*(f.region for f in rows)))
        print(f"  {label} adjacent={ceiling:.4f} regional={saved:.4f} splits={cuts:.3f} "
              f"zero opportunities={mean(f.region[0]==0 for f in rows):.2%}")
    upper = mean(f.region[0] for f in detail)
    print(f"  detailed draws={calls:.3f} max reduction={upper/calls:.3%}")


if __name__ == '__main__':
    combined = []
    cities = sys.argv[1:] or ['BE','BA','BO']
    for city in cities:
        rows = load(city)
        report(city,rows)
        combined.extend(rows)
    if len(cities) > 1:
        report('overall',combined)
