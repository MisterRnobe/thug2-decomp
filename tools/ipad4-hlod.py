"""Estimate net draw savings of fixed and visibility-dependent clusters."""
from pathlib import Path
from statistics import mean
import runpy
import sys

root = Path(__file__).parent
read = runpy.run_path(str(root / 'ipad4-world.py'))['read']
validate = runpy.run_path(str(root / 'ipad4-residency.py'))['read']


def route(city):
    path = Path(f'out/ipad4/hlod-{city}-probe.log')
    name, frames = read(path, skip_bad_profiles=True)
    if name != city:
        raise ValueError(f"{path}: wrong map")
    validate(path)
    samples, pages = {}, {}
    for line in path.read_text().splitlines():
        if line.startswith("residency "):
            _, tick, count, *_ = line.split()
            pages[int(tick)] = int(count)
        if not line.startswith("hlod "):
            continue
        tick, draws, *values = map(int,line.split()[1:])
        if tick in samples or len(values) != 36 or min(values)<0:
            raise ValueError(f"{path}: invalid sample {tick}")
        groups = [values[i:i+6] for i in range(0,36,6)]
        for i, row in enumerate(groups):
            full, meshes, faces, removed, partial, dynamic = row
            if (full*2 > meshes or full > partial or not removed <= dynamic <= draws or
                    removed > meshes or faces < meshes or
                    (i%3 and any(a > b for a,b in zip(row,groups[i-1])))):
                raise ValueError(f"{path}: bad grouping at {tick}")
        samples[tick] = draws,groups
    for f in frames:
        draws, f.hlod = samples[f.tick]
        if draws != pages[f.tick]:
            raise ValueError(f"{path}: static draw mismatch at {f.tick}")
    return frames


def report(label, rows):
    detail = [r for r in rows if r.profile]
    calls = mean(sum(r.profile[k][1] for k in ('drawStatic','drawLayer','drawDirect')) for r in detail)
    plain = sorted((r for r in rows if not r.profile),key=lambda r:r.world)
    slow = plain[-max(1,len(plain)//10):]
    print(f"{label} frames={len(rows)} detailed_world_draws={calls:.2f}")
    legs = {r.leg for r in rows}
    for i in range(6):
        def net(r, dynamic=False):
            full, _, _, removed, partial, cut = r.hlod[i]
            return cut-partial if dynamic else removed-full
        full, meshes, faces, removed, partial, cut = map(mean,zip(*(r.hlod[i] for r in rows)))
        print(f"  {8 << (i//3):2d}m >{15+10*(i%3)}m groups={full:.2f} meshes={meshes:.2f} faces={faces:.1f} "
              f"removed={removed:.2f} net={removed-full:.2f} ({mean(net(r) for r in detail)/calls:.2%}) "
              f"slow={mean(net(r) for r in slow):.2f} partial_net={cut-partial:.2f} "
              f"({mean(net(r,True) for r in detail)/calls:.2%})")

        if i in (3,4):
            scores = [(mean(net(r) for r in rows if r.leg==leg), leg) for leg in legs]
            print("    best legs " + " ".join(f"{leg}={score:.2f}" for score,leg in sorted(scores,reverse=True)[:3])
                  + f" negative_frames={mean(net(r)<0 for r in rows):.1%}")


if __name__ == '__main__':
    all_frames = []
    for city in sys.argv[1:] or ['BE','BA','BO']:
        rows = route(city)
        report(city,rows)
        all_frames.extend(rows)
    if len(all_frames)>len(rows):
        report("Overall",all_frames)
