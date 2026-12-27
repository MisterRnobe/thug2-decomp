"""Estimate distance LOD budgets for static world meshes on iPad routes."""
from pathlib import Path
from statistics import mean
import runpy
import sys

root = Path(__file__).parent
read = runpy.run_path(str(root / 'ipad4-world.py'))['read']
validate = runpy.run_path(str(root / 'ipad4-residency.py'))['read']


def route(city):
    path = Path(f'out/ipad4/geomlod-{city}-probe.log')
    name, frames = read(path, skip_bad_profiles=True)
    if name != city:
        raise ValueError(f"{path}: wrong map")
    validate(path)
    samples = {}
    for line in path.read_text().splitlines():
        if not line.startswith('geomlod '):
            continue
        tick, *values = map(int,line.split()[1:])
        if tick in samples or len(values) != 29 or min(values) < 0:
            raise ValueError(f"{path}: bad sample at {tick}")
        visible, missing, faces, vertices, fixed = values[:5]
        if missing > visible or fixed > faces:
            raise ValueError(f"{path}: inconsistent totals at {tick}")
        for i in (5,13,21):
            mesh, tris, used, inner, removed, dense, tiny, small = values[i:i+8]
            if (mesh > visible or tris > fixed or not inner <= used <= vertices or
                    removed > min(2*inner,tris) or max(dense,small) > tris or tiny > mesh or
                    (i > 5 and any(values[j] > values[j-8] for j in range(i,i+8)))):
                raise ValueError(f"{path}: inconsistent distance bins at {tick}")
        samples[tick] = values
    for f in frames:
        f.geometry = samples[f.tick]
    return frames


def report(label, rows):
    cols = list(map(mean,zip(*(r.geometry for r in rows))))
    meshes, missing, faces, vertices, fixed = cols[:5]
    print(f"{label} frames={len(rows)} visible={meshes:.1f} missing={missing:.2f} faces={faces:.1f} "
          f"used={vertices:.1f} static_opaque_faces={fixed:.1f}")
    for i, depth in zip((5,13,21),(15,25,35)):
        mesh, tris, used, inner, removed, dense, tiny, small = cols[i:i+8]
        print(f"  >{depth}m meshes={mesh:.1f} faces={tris:.1f} ({tris/faces:.2%}) used={used:.1f} "
              f"interior={inner:.1f} removable={removed:.1f} ({removed/faces:.2%}) "
              f"faces_in_64plus={dense:.1f} tiny={tiny:.1f} tiny_faces={small:.1f}")


if __name__ == '__main__':
    all_frames = []
    for city in sys.argv[1:] or ['BE','BA','BO']:
        rows = route(city)
        report(city, rows)
        all_frames.extend(rows)
    if len(all_frames) > len(rows):
        report('Overall', all_frames)
    plain = sorted((r for r in all_frames if not r.profile), key=lambda r: r.world)
    report('Slowest world decile', plain[-max(1,len(plain)//10):])
