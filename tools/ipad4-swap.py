"""Measure the residual present cost when a GL completion barrier precedes swap."""
import argparse
from math import ceil, isfinite
from pathlib import Path
import runpy
from statistics import mean, median

read = runpy.run_path(str(Path(__file__).with_name('ipad4-world.py')))['read']
matched = runpy.run_path(str(Path(__file__).with_name('ipad4-position-repeat.py')))['matched']


def attach(frames, lines, mode):
    data, cpu, views = {}, {}, {}
    variant = {"swapA":0, "swapB":1, "swapPixels":2}[mode]
    for line in lines:
        if line.startswith('swapcheck '):
            _,tick,reverse,sync,finish,swap,ok,error = line.split()
            t = int(tick)
            if not 300 <= t < 3900:
                continue
            timing = float(finish),float(swap)
            expected = 0 if variant==2 else ((t-300)//240 % 2) ^ variant
            if (t in data or int(reverse)!=variant or int(sync)!=expected
                    or ok!='1' or error!='0' or any(not isfinite(x) or x<0 for x in timing)):
                raise ValueError(f'Bad swap sample at {t}')
            data[t] = expected,*timing
        elif line.startswith('swapview '):
            _,tick,count = line.split()
            views[int(tick)] = int(count)
        elif line.startswith('phase '):
            fields = line.split()
            if len(fields)==16:
                cpu[int(fields[1])] = float(fields[-1])
    for f in frames:
        if variant==2 and views.get(f.tick,0)<1:
            raise ValueError(f"No reduced viewport at {f.tick}")
        if f.tick not in data or f.tick not in cpu:
            raise ValueError(f'Missing swap sample at {f.tick}')
        f.sync,f.barrier,f.present = data[f.tick]
        f.present_cpu = cpu[f.tick]
        if (f.barrier+f.present > f.phase[-1]+.01 or not isfinite(f.present_cpu) or f.present_cpu<0):
            raise ValueError(f'Inconsistent phase at {f.tick}')


def route(city,mode):
    path = Path(f'out/ipad4/{mode}-{city}.log')
    lines = path.read_text().splitlines()
    settings = {tuple(s.split()[1:5]) for s in lines if s.startswith('retina60 ')}
    modes = {s.split(' particles ')[1].split()[0] for s in lines if s.startswith('scene ') and ' particles ' in s}
    if ('Display scale 16/8 drawable 2048x1536' not in lines or settings!={('2048','1536','1','60')}
            or modes!={'limited'} or any('resize failed' in s or 'incomplete GL=' in s for s in lines)):
        raise ValueError(f'Unexpected mode {path}')
    name,frames = read(path,skip_bad_profiles=True)
    if name!=city:
        raise ValueError(f'Wrong city {name}')
    attach(frames,lines,mode)
    return frames


def report(label,frames):
    for sync in (0,1):
        g = sorted((f for f in frames if not f.profile and f.sync==sync),key=lambda f:f.wall)
        if not g:
            continue
        cut = ceil(.95*len(g))-1
        print(f'{label} sync={sync} n={len(g)} FPS={1000/mean(f.wall for f in g):.2f} p95={g[cut].wall:.2f} '
              f'over20={mean(f.wall>20 for f in g):.2%}')
        for tag,group in [('mean',g),('tail',g[cut:])]:
            print(f'  {tag} n={len(group)} frame={mean(f.wall for f in group):.3f} '
                  f'finish={mean(f.barrier for f in group):.3f} present={mean(f.present for f in group):.3f} '
                  f'phase={mean(f.phase[-1] for f in group):.3f} phaseCPU={mean(f.present_cpu for f in group):.3f} '
                  f'present>16.67={sum(f.present>1000/60 for f in group)}')


def report_pairs(city,pairs,mode):
    if not pairs:
        raise ValueError(f'No comparable legs in {city}')
    for index,name in enumerate(('control',mode)):
        group = [f for pair in pairs for f in pair[index]]
        report(city+' '+name,group)
        print(f'  draws/frame={mean(f.counters["calls"] for f in group if not f.profile):.2f}')


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mode', choices=['swapA','swapB','swapPixels','compare','pixels'])
    parser.add_argument('cities', nargs='*', default=['BO','BA','BE'])
    args = parser.parse_args()
    pooled = []
    for city in args.cities:
        if city not in ('BO','BA','BE'):
            parser.error('expected BO, BA or BE')
        if args.mode not in ('compare','pixels'):
            report(city,route(city,args.mode))
            continue
        a,b = [route(city,mode) for mode in ('swapA','swapB')]
        px = route(city,'swapPixels') if args.mode=='pixels' else None
        pairs = []
        for leg in sorted({f.leg for f in a}):
            groups = [[f for f in run if f.leg==leg] for run in (a,b)]
            if groups[0][0].sync:
                groups.reverse()
            if px is not None:
                groups[1] = [f for f in px if f.leg==leg]
            if not matched(groups):
                print('excluded',leg)
                continue
            pairs.append(groups)
        report_pairs(city,pairs,args.mode)
        pooled.extend(pairs)
    if pooled:
        report_pairs('overall',pooled,args.mode)
        if args.mode=='pixels':
            others = [pair for pair in pooled if pair[0][0].leg!='BO/Gurney']
            if others and len(others)!=len(pooled):
                report_pairs('outside-Gurney',others,args.mode)
        for key in ('wall','barrier','present','present_cpu'):
            differences = [mean(getattr(f,key) for f in b if not f.profile)-
                           mean(getattr(f,key) for f in a if not f.profile) for a,b in pooled]
            print(f'{key} paired median={median(differences):+.3f} lower={sum(v<0 for v in differences)}/{len(pooled)}')
        for pair in pooled:
            values = []
            for group in pair:
                plain = [f for f in group if not f.profile]
                values.append(f'fps={1000/mean(f.wall for f in plain):.2f} present={mean(f.present for f in plain):.3f} '
                              f'calls={mean(f.counters["calls"] for f in plain):.1f}')
            print(pair[0][0].leg, ' -> '.join(values))
