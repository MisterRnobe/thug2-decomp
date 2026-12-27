"""Analyze the four balanced Gurney conditions. Times are elapsed ms, not GPU counters."""
from argparse import ArgumentParser
from math import ceil, dist, isfinite
from pathlib import Path
from statistics import mean, median

ORDER = (3,2,0,1, 2,1,3,0, 1,0,2,3, 0,3,1,2)
NAMES = ('1024 off', '1024 limited', '2048 off', '2048 limited')


LAYERS = ('off','quarter','half','limited')


def read(lines, layers=False, cost=False):
    layers = layers or cost
    cost_runs = []
    stamps, frames, legs, runs = {}, {}, [], []
    city = launch = fields = None
    scales = []
    for line in lines:
        if line.startswith('diagnostic: THUG2 '):
            if launch:
                raise ValueError('multiple launches')
            launch = line.split()[3]
        elif line.startswith('city map '):
            city = line.split()[2]
        elif line.startswith('city leg '):
            _, _, name, a, b, end = line.split()
            legs.append((name,int(a),int(b),int(end)))
        elif line.startswith('gurney cost '):
            cost_runs.append(tuple(map(int,line.split()[2:])))
        elif line.startswith('gurney run '):
            runs.append(tuple(map(int,line.split()[2:])))
        elif line.startswith('Display scale '):
            _, _, scale, _, size = line.split()
            scale = int(scale.split('/')[0])
            if size != f'{128*scale}x{96*scale}':
                raise ValueError(line)
            scales.append(scale)
        elif 'resize failed' in line or 'incomplete GL=' in line or line.startswith('worldprofile '):
            raise ValueError(line)
        elif line.startswith('gurney sample '):
            _, _, tick, scale, limit, direct, ok, cx, cz, mode = line.split()
            tick = int(tick)
            if tick in stamps:
                raise ValueError('duplicate sample')
            stamps[tick] = (int(scale),int(limit),int(direct),int(ok),mode,float(cx),float(cz))
        elif line.startswith('jump tick '):
            fields = line.split()[1:]
        elif line.startswith('jump ') and line.split()[1].isdigit():
            row = dict(zip(fields,map(float,line.split()[1:]),strict=True))
            tick = int(row['tick'])
            if tick in frames or not all(map(isfinite,row.values())):
                raise ValueError(f'bad frame {tick}')
            frames[tick] = row
    if launch != 'BO' or city != launch or runs != list(enumerate(ORDER)):
        raise ValueError('wrong city, order or incomplete run')
    if cost_runs != (list(enumerate(ORDER)) if cost else []):
        raise ValueError('wrong cost experiment')
    if legs != [('Gurney',360+240*i,540+240*i,4140) for i in range(16)] or max(frames,default=0)<4140:
        raise ValueError('route incomplete')
    expected = []
    for v in ORDER:
        scale = 16 if layers or v&2 else 8
        if not expected or expected[-1]!=scale:
            expected.append(scale)
    if scales[:len(expected)] != expected:
        raise ValueError(f'unexpected drawable sequence {scales}')
    sections = []
    for (_,a,b,_),v in zip(legs,ORDER,strict=True):
        group = {}
        for tick in sorted(t for t in frames if a<=t<b):
            f = frames[tick]
            meta = stamps.get(tick)
            mode = 'quarter' if cost else LAYERS[v] if layers else ('limited' if v&1 else 'off')
            if not meta or meta[:5] != (16 if layers or v&2 else 8,60,1,1,mode):
                raise ValueError(f'unexpected settings or failed present at tick {tick}: {meta}')
            f['cx'],f['cz'] = meta[-2:]
            times = [f[k] for k in ('pre_ms','draw_ms','swap_ms')]
            if min(times)<0 or not all(isfinite(x) for x in meta[-2:]):
                raise ValueError(f'invalid timings or camera at {tick}')
            f['wall'] = sum(times)
            group[tick-a] = f
        if not 2700 < sum(f['wall'] for f in group.values()) < 3300:
            raise ValueError(f'incomplete timing at {a}')
        if bool(sum(f['sprites'] for f in group.values())) != (cost or (bool(v) if layers else bool(v&1))):
            raise ValueError(f'particle counter mismatch at {a}')
        if layers:
            reduced = sum(f['half'] for f in group.values())
            resolved = sum(f['layers'] for f in group.values())
            expected_passes = (v!=2, v!=1) if cost else (v in (1,2),)*2
            if (bool(reduced),bool(resolved)) != expected_passes:
                raise ValueError(f'particle layer fallback at {a}: {reduced}/{resolved}')
        if max(f['x'] for f in group.values())-min(f['x'] for f in group.values()) < 800:
            raise ValueError(f'short run at {a}')
        sections.append(group)
    return sections


def check_path(groups):
    # Compare identical simulation ticks, never frame numbers.
    ref = groups[0]
    for i,group in enumerate(groups[1:],1):
        common = group.keys() & ref.keys()
        if len(common)<15:
            raise ValueError(f'insufficient common ticks in run {i}')
        for keys in [('x','riderY','z'),('cx','cameraY','cz')]:
            errors = sorted(.0254*dist([ref[t][k] for k in keys],[group[t][k] for k in keys]) for t in common)
            if median(errors)>1 or errors[ceil(.9*len(errors))-1]>3:
                raise ValueError(f'divergent {keys} in run {i}')


def report(groups, layers=False, cost=False):
    layers = layers or cost
    names = ('no depth','no resolve','no quads','quarter') if cost else LAYERS if layers else NAMES
    check_path(groups)
    blocks = []
    for i in range(0,len(groups),4):
        blocks.append({v:mean(f['wall'] for f in g.values())
                       for v,g in zip(ORDER[i:i+4],groups[i:i+4],strict=True)})
    for v,name in enumerate(names):
        rows = [f for k,g in zip(ORDER,groups,strict=True) if k==v for f in g.values()]
        times = sorted(f['wall'] for f in rows)
        print(f'{name:14} n={len(rows)} FPS={1000/mean(times):.2f} p95={times[ceil(.95*len(times))-1]:.2f}',
              ' '.join(f'{k}={mean(f[k] for f in rows):.2f}' for k in
                       ('draw_ms','swap_ms','thread_ms','steps','sprites','calls')))
        if layers:
            print(f'  reduced/frame={mean(f["half"] for f in rows):.2f} resolves/frame={mean(f["layers"] for f in rows):.2f}')
    pairs = [(3,0),(3,1),(3,2)] if cost else [(3,2),(1,0),(3,1),(2,0)] + ([(2,1)] if layers else [])
    for a,b in pairs:
        delta = [block[a]-block[b] for block in blocks]
        print(f'{names[a]} minus {names[b]}: median {median(delta):+.2f} ms, blocks',
              ' '.join(f'{d:+.2f}' for d in delta))


if __name__ == '__main__':
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('log',type=Path)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--layers',action='store_true')
    modes.add_argument('--cost',action='store_true')
    args = parser.parse_args()
    report(read(args.log.read_text().splitlines(),args.layers,args.cost),args.layers,args.cost)
