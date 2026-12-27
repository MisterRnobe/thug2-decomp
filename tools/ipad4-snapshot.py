"""Inspect a DJ renderer snapshot and validate its optional replay timings."""
import argparse
from pathlib import Path
import math
import re
import struct
from statistics import mean


def clip(poly, distance):
    """Clip a camera-space polygon against one frustum plane."""
    out = []
    for p, q in zip(poly, poly[1:] + poly[:1]):
        a, b = distance(p), distance(q)
        if a >= 0:
            out.append(p)
        if (a >= 0) != (b >= 0):
            out.append(tuple(x + (y-x)*a/(a-b) for x, y in zip(p, q)))
    return out


def area(poly):
    # DJ perspective, default near plane. No occlusion, texture or alpha test.
    for plane in (lambda v:v[2]-2, lambda v:v[2]+v[0], lambda v:v[2]-v[0],
                  lambda v:v[2]+v[1], lambda v:v[2]-v[1]):
        poly = clip(poly, plane)
    xy = [(x/z, y/z) for x, y, z in poly]
    return abs(sum(x*b-y*a for (x,y),(a,b) in zip(xy, xy[1:]+xy[:1]))) / 8


def coverage(values, data):
    eye = values[19:22]
    angle, aspect, zoom = values[-3:]
    if not (0 < angle < 180 and aspect > 0 and zoom > 0):
        raise ValueError('invalid DJ lens')
    sx = math.tan(math.radians(angle/2)) / zoom

    def view(p):
        def axis(i):
            return sum((a-b)*c for a,b,c in zip(p,eye,values[i:i+3]))
        return axis(3)/sx, axis(7)*aspect/(1.1*sx), -axis(11)

    vertices = struct.iter_unpack('<3fI2f', data)
    for quad in zip(vertices,vertices,vertices,vertices):
        a,b,c,d = map(view,quad)
        size = area([a,b,c]) + area([a,c,d])
        if size > 0:
            yield size, quad[0][3] >> 24


def inspect(path, level):
    names = {}
    for qb in level.glob('*.qb'):
        for m in re.finditer(rb'\x2b(.{4})([\x20-\x7e]+)\0', qb.read_bytes(), re.S):
            names[int.from_bytes(m[1], 'little')] = m[2].decode()
    distant = {0xeef23ee1,0xed56711e,0x77fb6f5b,0xc67b22dd,0xc7d1d6ef,0x5ed88755,0x9cc65623}
    counts = [0, 0, 0]
    with path.open('rb') as f:
        magic, tick, batches, *values = struct.unpack('<3I26f', f.read(116))
        if magic != 0x314a4457 or not 1 <= batches <= 512 or not all(map(math.isfinite, values)):
            raise ValueError('invalid DJ snapshot')
        eye = values[19:22]
        print(f'tick={tick} rider={values[:3]} camera={eye} lens={values[-3:]}')
        for _ in range(batches):
            label, tex, ribbon, count = struct.unpack('<4I', f.read(16))
            if ribbon > 1 or not 1 <= count <= 16384-sum(counts):
                raise ValueError('invalid batch')
            counts[1 if ribbon else 2 if label in distant else 0] += count
            data = f.read(96*count)
            if len(data) != 96*count:
                raise ValueError('truncated geometry')
            distance = min(math.dist(eye,v[:3]) for v in struct.iter_unpack('<3fI2f', data))
            visible = list(coverage(values, data))
            screen = sum(v[0] for v in visible)
            alpha = [v[1] for v in visible]
            print(f'{label:08x} {names.get(label,"?"):32} tex={tex:08x} ribbon={ribbon} '
                  f'quads={count:4} nearest_vertex={distance:.1f} '
                  f'in_view={len(visible)} screen_sum={screen:.3f} '
                  f'alpha0={min(alpha,default=0)}..{max(alpha,default=0)}')
        if f.read(1):
            raise ValueError('trailing data')
    print(f'{batches} batches, {counts[1]} ribbon segments, {counts[0]+counts[2]} sprites ({counts[2]} remote)')
    return tick, batches, counts


def report(log, tick, batches, counts):
    lines = log.read_text().splitlines()
    if (f'snapshot load ok=1 tick={tick} batches={batches}' not in lines or
            'snapshot replayed' not in lines or
            {tuple(s.split()[1:5]) for s in lines if s.startswith('retina60 ')} != {('2048','1536','1','60')}):
        raise ValueError('wrong snapshot, display mode or incomplete run')
    samples = [s.split()[2:] for s in lines if s.startswith('snapshot sample ')]
    order = (3,1,2,0,5,9,4,8,8,4,9,5,0,2,1,3) if len(samples)==960 else (3,1,2,0,0,2,1,3)
    if len(samples) != 60*len(order):
        raise ValueError('incomplete replay')
    groups = {m:[] for m in sorted(set(order))}
    for i, row in enumerate(samples):
        index, mask, hits, extra, quads = map(int, row[:5])
        wall, swap = map(float, row[5:])
        if (index != i or mask != order[i//60] or
                not 0 <= swap <= wall or not 0 < wall < 10000):
            raise ValueError(f'bad frame {i}')
        if i%60 < 15:
            continue
        expected = sum(n for n, bits in zip(counts, (10,1,6)) if mask & bits)
        if hits != batches or quads != expected:
            raise ValueError(f'frame {i}: matched {hits}/{batches}, quads {quads}/{expected}')
        groups[mask].append((wall,swap,extra))
    labels = {0:'none', 1:'ribbons', 2:'sprites', 3:'all', 4:'remote', 5:'ribbons+remote',
              8:'other', 9:'ribbons+other'}
    for mask, rows in groups.items():
        label = labels[mask]
        wall,swap,extra = zip(*rows)
        print(f'{label}: n={len(rows)} fps={1000/mean(wall):.2f} p95={sorted(wall)[85]:.2f} ms '
              f'swap={mean(swap):.2f} ms extra_live_batches_suppressed={max(extra)}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('snapshot', type=Path)
    parser.add_argument('--log', type=Path)
    parser.add_argument('--level', type=Path, default=Path('out/macos-game-data/Data/levels/DJ'))
    args = parser.parse_args()
    info = inspect(args.snapshot, args.level)
    if args.log:
        report(args.log, *info)
