"""Estimate savings from reordering visible page draws in the opaque pass."""
from pathlib import Path
from statistics import mean
import runpy
import argparse

root = Path(__file__).parent
read = runpy.run_path(str(root / 'ipad4-world.py'))['read']
validate = runpy.run_path(str(root / 'ipad4-residency.py'))['read']


def route(city, repeat=False, *, path=None):
    suffix = '.repeat' if repeat else ''
    path = path or Path(f'out/ipad4/order-{city}-probe{suffix}.log')
    name, frames = read(path, skip_bad_profiles=True)
    if name != city:
        raise ValueError(f"{path}: wrong city")
    validate(path)
    samples, pages = {}, {}
    for line in path.read_text().splitlines():
        if line.startswith('opaque_order '):
            tick, draws, eligible, strict, loose, ceiling = map(int,line.split()[1:])
            if tick in samples or not 0 <= strict <= loose <= ceiling <= max(0,eligible-1) or not 0 <= eligible <= draws:
                raise ValueError(f"{path}: invalid counters at {tick}")
            samples[tick] = draws, eligible, strict, loose, ceiling
        elif line.startswith('residency '):
            _, tick, count, *_ = line.split()
            pages[int(tick)] = int(count)
    for f in frames:
        f.order = samples[f.tick]
        if f.order[0] != pages[f.tick]:
            raise ValueError(f"{path}: page count mismatch at {f.tick}")
    return frames


def report(city, frames):
    detail = [f for f in frames if f.profile]
    calls = mean(sum(f.profile[k][1] for k in ('drawStatic','drawLayer','drawDirect')) for f in detail)
    print(city, len(frames), "frames", " ".join(
        f"{key}={mean(v):.3f}" for key,v in zip(
            "page eligible strict loose ceiling".split(),zip(*(f.order for f in frames)),strict=True)))
    print(f"  detailed draws={calls:.3f}",end="")
    for i, key in enumerate(('strict','loose','ceiling'),2):
        saved = mean(f.order[i] for f in detail)
        print(f" {key}={calls-saved:.3f} (-{saved/calls:.2%})",end="")
    print()
    plain = sorted((f for f in frames if not f.profile), key=lambda f: f.world)
    slow = plain[-max(1,len(plain)//10):]
    print(f"  slowest world decile ({len(slow)} plain frames) "
          f"strict={mean(f.order[2] for f in slow):.3f} ceiling={mean(f.order[4] for f in slow):.3f}")
    print(f"  no strict savings={mean(f.order[2] == 0 for f in frames):.2%}")
    legs = {f.leg for f in frames}
    for key in sorted(legs):
        rows = [f.order for f in frames if f.leg == key]
        print(f"  {key} " + " ".join(f"{mean(col):.2f}" for col in list(zip(*rows))[2:]))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runs', choices=['first','repeat','both'], default='first')
    parser.add_argument('cities', nargs='*')
    args = parser.parse_args()
    runs = [False, True] if args.runs == 'both' else [args.runs == 'repeat']
    cities = args.cities or ['BE','BA','BO']
    all_frames = []
    for city in cities:
        rows = [f for repeat in runs for f in route(city, repeat)]
        report(city, rows)
        all_frames.extend(rows)
    if len(cities) > 1:
        report('Overall', all_frames)
