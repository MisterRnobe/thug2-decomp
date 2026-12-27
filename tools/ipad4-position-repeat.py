"""Summarize paired position tests with reversed launch order in the second round."""
from math import ceil, dist
from pathlib import Path
from statistics import mean, median
import runpy

root = Path('out/ipad4')
world = runpy.run_path(str(Path(__file__).with_name('ipad4-world.py')))
check = runpy.run_path(str(Path(__file__).with_name('ipad4-retina.py')))['position_stats']


def load(directory, city, mode):
    path = directory/f'{mode}-{city}.log'
    lines = path.read_text().splitlines()
    check(lines,mode)
    settings = {tuple(line.split()[1:5]) for line in lines if line.startswith('retina60 ')}
    if settings != {('2048','1536','1','60')}:
        raise ValueError(f'Unexpected display or range in {path}')
    actual, frames = world['read'](path,skip_bad_profiles=True)
    if actual != city:
        raise ValueError(f'Wrong city in {path}')
    return frames


def matched(groups):
    paths = [{f.tick: tuple(f.counters[k] for k in ('x','riderY','z')) for f in g} for g in groups]
    common = paths[0].keys() & paths[1].keys()
    errors = sorted(dist(paths[0][t],paths[1][t])*.0254 for t in common)
    return len(errors)>=15 and errors[ceil(len(errors)*.9)-1]<=3


def summarize(label, pairs):
    if not pairs:
        raise ValueError('No matching routes')
    def avg(group):
        return mean(f.wall for f in group)
    deltas = [avg(b)-avg(a) for a,b in pairs]
    print(f'{label} faster={sum(t<0 for t in deltas)}/{len(pairs)} median_delta_ms={median(deltas):+.3f}')
    for mode,groups in zip(('posbase','pos16'),zip(*pairs)):
        frames = [f for g in groups for f in g]
        times = sorted(f.wall for f in frames)
        print(f'  {mode} n={len(times)} fps={1000/mean(times):.2f} p95={times[ceil(.95*len(times))-1]:.2f} '
              f'over20={sum(t>20 for t in times)/len(times):.2%} CPU={mean(f.cpu for f in frames):.3f} '
              f'world={mean(f.world for f in frames):.3f} swap={mean(f.phase[-1] for f in frames):.3f}')


def main():
    pooled = []
    for city in ('BE','BA','BO'):
        pairs = []
        for directory in (root/'position-first',root):
            runs = [load(directory,city,m) for m in ('posbase','pos16')]
            for leg in sorted({f.leg for f in runs[0]}):
                groups = [[f for f in frames if f.leg==leg] for frames in runs]
                if not matched(groups):
                    print('excluded',directory,leg)
                    continue
                pairs.append([[f for f in g if not f.profile] for g in groups])
        summarize(city,pairs)
        pooled.extend(pairs)
    summarize('pooled',pooled)


if __name__ == '__main__':
    main()
