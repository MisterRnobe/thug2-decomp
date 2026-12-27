"""Report Retina routes, separating sampled world profiles from plain frames."""
from math import ceil, dist, isfinite
from pathlib import Path
import runpy
from statistics import mean, median
import argparse

read = runpy.run_path(str(Path(__file__).with_name('ipad4-world.py')))['read']


def texture_stats(lines):
    last = (0,0,0,0.)
    for line in lines:
        if line.startswith('rgb565 '):
            _, n, p, t, errors, ms = line.split()
            row = int(n), int(p), int(t), float(ms)
            if (int(errors) or row[1]>row[2] or not isfinite(row[3])
                    or any(v<prev for v,prev in zip(row,last))):
                raise ValueError(f'invalid RGB565 counters: {line}')
            last = row
    modes = {s.split(' particles ')[1].split()[0] for s in lines
             if s.startswith('scene ') and ' particles ' in s}
    if not last[0] or not last[1] or modes != {'limited'}:
        raise ValueError('no packed textures or unexpected mode')
    return last


def check_indices(lines, mode):
    controls = [s for s in lines if s.startswith('index control ')]
    reports = [s for s in lines if s.startswith('indexring ')]
    if any('index upload failed' in s or 'Level VBO upload failed' in s for s in lines):
        raise ValueError('buffer upload failure')
    if mode == 'control':
        if reports or not controls or any(s!='index control GL=0' for s in controls):
            raise ValueError('wrong control or GL error')
        return
    if controls or not reports:
        raise ValueError('missing ring activity')
    last = (0,0,0)
    for line in reports:
        _, blocks, draws, size, errors, gl = line.split()
        row = int(blocks), int(draws), int(size)
        if (gl!='GL=0' or int(errors) or row[1]!=last[1]+8192 or row[0]<=last[0]
                or row[0]>row[1] or row[2]<=last[2] or row[2]%6):
            raise ValueError(line)
        last = row
    if last[0]<=32:
        raise ValueError('no index buffer reuse')
    return last


def position_stats(lines,mode):
    stride = 20 if mode=='pos16' else 24
    last = (0,0,0,0.)
    for line in lines:
        if 'Level VBO upload failed' in line:
            raise ValueError(line)
        if not line.startswith('positionprobe '):
            continue
        _, width, uploads, vertices, draws, rejected, error, gl = line.split()
        row = int(uploads),int(vertices),int(draws),float(error)
        if (int(width)!=stride or int(rejected) or gl!='GL=0' or not isfinite(row[3])
                or row[3]>(1.375 if stride==20 else 0) or any(v<u for v,u in zip(row,last))):
            raise ValueError(line)
        last = row
    if not min(last[:3]):
        raise ValueError('no page draws or uploads')
    return stride,*last


def material_stats(lines,mode):
    control = [line for line in lines if line.startswith('matbase ')]
    rows = [line for line in lines if line.startswith('matcache ')]
    if mode=='matbase':
        if rows or not control or any(line!='matbase GL=0' for line in control):
            raise ValueError('invalid material control')
        return
    if control:
        raise ValueError('mixed material modes')
    last = (0,)*7
    for line in rows:
        _, *values, gl = line.split()
        row = tuple(map(int,values))
        calls, fills, hits, anim, reuse, checks, errors = row
        if (gl!='GL=0' or errors or hits+fills>calls or anim>fills or reuse>hits or checks>hits
                or any(a<b for a,b in zip(row,last))):
            raise ValueError(line)
        last = row
    if not last[2] or not last[5]:
        raise ValueError('missing hits or validation')
    return last


def entity_stats(lines,mode):
    samples = []
    for line in lines:
        if not line.startswith('entitywalk '):
            continue
        dense, *row = map(int,line.split()[1:])
        ticks, visited, builds, restarts, checks, objects, errors, linked, packed, total = row
        if (dense!=int(mode=='entity-dense') or errors or min(row)<0 or ticks!=60*checks
                or ticks!=240*(len(samples)+1) or (samples and any(a<b for a,b in zip(row,samples[-1])))):
            raise ValueError(line)
        samples.append(row)
    if len(samples)<15:
        raise ValueError('incomplete entity counters')
    # Drop the initial loading interval. These are aggregate samples over the
    # run, including transitions. The per-leg comparison uses the tick scopes.
    diff = [b-a for a,b in zip(samples[0],samples[-1])]
    if not min(diff[1],diff[5],diff[7],diff[8],diff[9]):
        raise ValueError('missing walk timings')
    # Each complete 240-tick interval contains four paired samples.
    blocks = [tuple((b[k]-a[k])/4000 for k in (7,8)) for a,b in zip(samples,samples[1:])]
    return diff, blocks


def pv_stats(lines,mode):
    control = [line for line in lines if line.startswith('pvbase ')]
    rows = [line for line in lines if line.startswith('pvrtc ')]
    if mode=='pvbase':
        if rows or not control or any(line!='pvbase GL=0' for line in control):
            raise ValueError('invalid PVRTC control')
        return
    if control:
        raise ValueError('mixed PVRTC modes')
    last = (0,0,0)
    for line in rows:
        _, n, p, t, errors, gl = line.split()
        row = int(n), int(p), int(t)
        if int(errors) or gl!='GL=0' or row[1]>row[2] or any(a<b for a,b in zip(row,last)):
            raise ValueError(line)
        last = row
    if not last[0] or not last[1]:
        raise ValueError('no PVRTC uploads')
    return last


def schedule_stats(lines, frames, mode):
    expected = {'tickbase':3, 'ticklate':4}[mode]
    samples = {}
    for line in lines:
        if not line.startswith('schedule '):
            continue
        tick, halves, lag, resets, window = map(int,line.split()[1:])
        if halves != expected or tick in samples or min(lag,resets,window)<0:
            raise ValueError(line)
        samples[tick] = lag, resets, window
    for f in frames:
        if f.tick not in samples:
            raise ValueError(f'missing scheduling sample {f.tick}')
        lag, resets, window = samples[f.tick]
        n = f.counters['steps']
        if resets or n!=f.counters['ticks'] or n!=1+f.counters['skips'] or window>n:
            raise ValueError(f'unexpected tick accounting at {f.tick}')
        f.lag = lag/1000
        f.window = window
    if not sum(f.window for f in frames):
        raise ValueError('skip threshold never reached')


def schedule_report(city, frames):
    # Include sampled frames for clock accounting. Only adjacent draws within
    # a leg can tell us whether two multi-step frames actually followed each other.
    hz = sum(f.counters['steps'] for f in frames)*1000/sum(f.wall for f in frames)
    multi = lambda f: f.counters['steps']>1
    pairs = [(a,b) for a,b in zip(frames,frames[1:]) if a.leg==b.leg and
             b.tick-a.tick==b.counters['steps'] and multi(a)]
    lag = sorted(f.lag for f in frames)
    print(f'{city} tickHz={hz:.3f} multi={mean(map(multi,frames)):.2%} '
          f'repeated={sum(multi(b) for a,b in pairs)}/{len(pairs)} '
          f'lag_ms={mean(lag):.3f} p95lag={lag[ceil(.95*len(lag))-1]:.3f} '
          f'window={sum(f.window for f in frames)}')


def size_stats(lines, frames):
    samples = {}
    for line in lines:
        if not line.startswith('sizeprobe '):
            continue
        tick, *values = map(int,line.split()[1:])
        if tick in samples or len(values)!=18 or min(values)<0:
            raise ValueError(f'invalid size sample {tick}')
        for i in range(0,18,3):
            meshes, triangles, calls = values[i:i+3]
            if calls>meshes or meshes>triangles:
                raise ValueError(f'inconsistent size counts {tick}')
        for i in range(3):
            column = values[3+i::3] + [values[i]]
            if column != sorted(column):
                raise ValueError(f'inconsistent size thresholds {tick}')
        samples[tick] = values
    if not frames or any(f.tick not in samples for f in frames):
        raise ValueError('incomplete size probe')
    for f in frames:
        f.sizes = samples[f.tick]
    totals = [sum(col) for col in zip(*(f.sizes for f in frames))]
    if not totals[2]:
        raise ValueError('no static draws')
    return totals


def report_sizes(city, frames):
    totals = [sum(col) for col in zip(*(f.sizes for f in frames))]
    calls = sum(f.counters['calls'] for f in frames)
    print(f'{city} frames={len(frames)} static/frame={totals[2]/len(frames):.2f} all/frame={calls/len(frames):.2f}')
    for j in range(5):
        i = 3*(j+1)
        m,t,c = totals[i:i+3]
        print(f'{city} <{2<<j}px meshes/frame={m/len(frames):.3f} triangles={t/totals[1]:.3%} '
              f'draws/frame={c/len(frames):.3f} static={c/totals[2]:.3%} all={c/calls:.3%}')


def route(city, limit=False, quarter=False, rgb565=False, index=None, schedule=None, pv=None, entity=None, material=None, position=None, sizeprobe=False, particles=False):
    limit = limit or particles or sizeprobe or quarter or rgb565 or bool(index or schedule or pv or entity or material or position)
    prefix = "rgb565" if rgb565 else "quarter" if quarter else "ret60" if limit else "retprof"
    if index:
        prefix = 'index-control' if index=='control' else 'ring'
    if schedule:
        prefix = schedule
    if pv:
        prefix = pv
    if entity:
        prefix = entity
    if material:
        prefix = material
    if position:
        prefix = position
    if sizeprobe:
        prefix = 'sizeprobe'
    if particles:
        prefix = 'particles'
    path = Path(f'out/ipad4/{prefix}-{city}.log')
    lines = path.read_text().splitlines()
    if 'Display scale 16/8 drawable 2048x1536' not in lines or any(
            'resize failed' in s or 'incomplete GL=' in s for s in lines):
        raise ValueError(f'{path}: invalid drawable')
    checks = [line.split()[1:5] for line in lines if line.startswith('retina60 ')]
    if not checks or any(row != ['2048','1536','1','60' if limit else '0'] for row in checks):
        raise ValueError(f'{path}: wrong mode {checks[:2]}')
    name, frames = read(path, skip_bad_profiles=True)
    if name != city:
        raise ValueError(f'{path}: wrong map')
    ui = {}
    for line in lines:
        if line.startswith('retina '):
            _, tick, *values = line.split()
            t = int(tick)
            if t in ui or len(values)!=8 or any(not isfinite(float(v)) or float(v)<0 for v in values):
                raise ValueError(f'{path}: invalid timer sample {t}')
            ui[t] = tuple(map(float,values[::2])), tuple(map(int,values[1::2]))
    for f in frames:
        f.ui, f.batches = ui[f.tick]
    if sizeprobe:
        size_stats(lines,frames)
    if position:
        stride, uploads, vertices, draws, error = position_stats(lines,position)
        print(f'{city} stride={stride} uploads={uploads} vertices={vertices} draws={draws} '
              f'bytes={vertices*stride} max_mm={error:.4f}')
    if material:
        stats = material_stats(lines,material)
        measured = [f.profile['material'] for f in frames if f.profile]
        print(f'{city} {material} material_ms={mean(t for t,n in measured):.4f} '
              f'calls={mean(n for t,n in measured):.1f}')
        if stats:
            calls,fills,hits,anim,reuse,checks,_ = stats
            print(f'{city} requests={calls} hits={hits} rate={hits/calls:.2%} '
                  f'animated_fills={anim} animated_hits={reuse} checks={checks}')
    if entity:
        totals, blocks = entity_stats(lines,entity)
        ticks, visited, builds, restarts, checks, objects, _, linked, packed, total = totals
        print(f'{city} {entity} blocks={len(blocks)} median_us '
              f'list={median(a for a,b in blocks):.3f} dense={median(b for a,b in blocks):.3f} '
              f'delta={median(b-a for a,b in blocks):+.3f}')
        print(f'{city} {entity} ticks={ticks} visits/tick={visited/ticks:.1f} builds={builds} restarts={restarts} '
              f'checks={checks} walk_us list={linked/checks/1000:.3f} dense={packed/checks/1000:.3f} '
              f'updates_ms={total/ticks/1e6:.4f}')
    if pv:
        stats = pv_stats(lines,pv)
        if stats:
            n, p, t = stats
            print(f'{city} PVRTC uploads={n} coverage={p/t:.2%} saved={3.5*p/2**20:.2f}MiB')
    if schedule:
        schedule_stats(lines,frames,schedule)
    if index:
        counters = check_indices(lines,index)
        if counters:
            blocks, draws, size = counters
            print(f'{city} ring blocks={blocks} draws={draws} draws/block={draws/blocks:.2f} bytes/block={size/blocks:.0f}')
    if rgb565:
        count, packed, total, ms = texture_stats(lines)
        print(f'{city} RGB565 uploads={count} coverage={packed/total:.1%} '
              f'upload reduction={packed*2/2**20:.2f} MiB packing={ms:.3f}ms')
    if quarter:
        scenes = [line for line in lines if line.startswith('scene ') and ' particles ' in line]
        if not scenes or any(' particles quarter ' not in line for line in scenes):
            raise ValueError(f'{path}: wrong particle setting')
        active = [f for f in frames if f.counters['half']]
        if not active or any(not f.counters['layers'] for f in active):
            raise ValueError(f'{path}: missing reduced particles or resolve')
    return frames


def report(city, frames):
    if hasattr(frames[0], "lag"):
        schedule_report(city,frames)
    plain = [f for f in frames if not f.profile]
    slow = [f for f in plain if f.wall > 20]
    wall = sorted(f.wall for f in plain)
    print(f'{city} n={len(frames)} allFPS={1000/mean(f.wall for f in frames):.2f} '
          f'plain={len(plain)} plainFPS={1000/mean(wall):.2f} p95={wall[ceil(.95*len(wall))-1]:.2f} over20={len(slow)/len(plain):.2%}')
    for label, rows in [('normal',[f for f in plain if f.wall<=20]),('slow',slow)]:
        if not rows:
            continue
        def avg(fn):
            return mean(map(fn, rows))
        fields = ['pre_ms','draw_ms','swap_ms','pace_ms','logic_ms','calls','steps','ticks','shadows']
        print(label, ' '.join(f'{k}={avg(lambda f:f.counters[k]):.3f}' for k in fields),
              f'world={avg(lambda f:f.world):.3f} cpu={avg(lambda f:f.cpu):.3f} '
              f'multi={avg(lambda f:f.counters["steps"]>1):.1%}')
        print('  ms/calls', ' '.join(f'{k}={avg(lambda f:f.ui[i]):.4f}/{avg(lambda f:f.batches[i]):.2f}'
                                    for i,k in enumerate(['text','sprites','shadowPass','effects'])))
    legs = {leg:[f for f in frames if f.leg==leg] for leg in {f.leg for f in frames}}
    for leg,rows in sorted(legs.items(),key=lambda item: -mean(f.wall for f in item[1]))[:3]:
        print(f'  {leg} fps={1000/mean(f.wall for f in rows):.2f} calls={mean(f.counters["calls"] for f in rows):.0f}')


def menu():
    # Ignore the first 60-frame window containing loading and the fade.
    lines = Path('out/ipad4/retprof-menu.log').read_text().splitlines()
    stamps = [s.split() for s in lines if s.startswith('retina60 ')]
    timings = [s.split() for s in lines if s.startswith('scene ')]
    if not stamps or len(stamps) != len(timings) or any(
            t[1:5] != ['2048','1536','1','0'] for t in stamps):
        raise ValueError('incomplete menu samples')
    windows = list(zip(stamps,timings))[1:]
    print(f'menu frames={60*len(windows)} '
          f'fps={1000/mean(sum(float(b[i]) for i in (3,6,9)) for a,b in windows):.2f} '
          f'swap={mean(float(b[9]) for a,b in windows):.3f} '
          f'hud={mean(float(a[5])+float(a[7]) for a,b in windows):.3f} '
          f'hudCalls={mean(int(a[6])+int(a[8]) for a,b in windows)/60:.2f}')


def compare(cities, quarter=False, rgb565=False, index=None, schedule=None, pv=None, entity=None, material=None, position=None):
    variant = quarter or rgb565
    before, after = ('ret60', 'quarter' if quarter else 'rgb565') if variant else ('max','60m')
    if index:
        variant = True
        before, after = 'control', 'ring'
    if schedule:
        variant = True
        before, after = 'tickbase', 'ticklate'
    if pv:
        variant = True
        before, after = 'pvbase', 'pvrtc'
    if entity:
        variant = True
        before, after = 'entity-list', 'entity-dense'
    if material:
        variant = True
        before, after = 'matbase', 'compiled'
    if position:
        variant = True
        before, after = 'posbase', 'pos16'
    faster = matched = 0
    deltas = []
    for city in cities:
        if position:
            runs = [route(city,position=m) for m in (before,after)]
        elif material:
            runs = [route(city,material=m) for m in (before,after)]
        elif entity:
            runs = [route(city,entity=m) for m in (before,after)]
        elif pv:
            runs = [route(city,pv=m) for m in (before,after)]
        elif schedule:
            runs = [route(city,schedule=m) for m in (before,after)]
        elif index:
            runs = [route(city,index=m) for m in (before,after)]
        else:
            runs = [route(city,True),route(city,True,quarter,rgb565)] if variant else [route(city),route(city,True)]
        legs = sorted({f.leg for f in runs[0]})
        for leg in legs:
            a,b = [[f for f in group if f.leg==leg and not f.profile] for group in runs]
            fps = [1000/mean(f.wall for f in g) for g in (a,b)]
            if variant:
                paths = [{f.tick: tuple(f.counters[k] for k in ('x','riderY','z'))
                          for f in group if f.leg == leg} for group in runs]
                common = paths[0].keys() & paths[1].keys()
                errors = sorted(.0254*dist(paths[0][t], paths[1][t]) for t in common)
                if len(common)<15 or errors[ceil(.9*len(errors))-1]>3:
                    print(leg, 'path mismatch, excluded from paired comparison')
                    continue
            if index or schedule or pv or entity or material or position:
                def metrics(group):
                    return (mean(f.wall for f in group), mean(f.world for f in group),
                            mean(f.cpu for f in group), mean(f.counters['swap_ms'] for f in group),
                            sum(f.counters['objects_ms'] for f in group)/sum(f.counters['ticks'] for f in group))
                delta = [y-x for x,y in zip(metrics(a),metrics(b))]
                if material:
                    times = [mean(f.profile['material'][0] for f in group if f.profile and f.leg==leg) for group in runs]
                    delta.append(times[1]-times[0])
                deltas.append(delta)
            matched += 1
            faster += fps[1] > fps[0]
            print(leg, f'fps {before}={fps[0]:.2f} {after}={fps[1]:.2f}',
                  f'calls {before}={mean(f.counters["calls"] for f in a):.1f} '
                  f'{after}={mean(f.counters["calls"] for f in b):.1f}')
    print(f'{after} faster on {faster}/{matched} sections')
    if deltas:
        print(f'paired median {after} minus {before} (ms)',
              ' '.join(f'{name}={median(col):+.3f}' for name,col in
                       zip(('frame','world','thread','swap','objects/tick','material'),zip(*deltas))))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--60m', dest='limit', action='store_true')
    variant = parser.add_mutually_exclusive_group()
    variant.add_argument('--particles', action='store_true')
    variant.add_argument('--quarter', action='store_true')
    variant.add_argument('--sizeprobe', action='store_true')
    variant.add_argument('--rgb565', action='store_true')
    for mode in ('ring','control'):
        variant.add_argument('--'+mode, dest='index', action='store_const', const=mode)
    for mode in ('tickbase','ticklate'):
        variant.add_argument('--'+mode, dest='schedule', action='store_const', const=mode)
    for mode in ('pvbase','pvrtc'):
        variant.add_argument('--'+mode, dest='pv', action='store_const', const=mode)
    for mode in ('entity-list','entity-dense'):
        variant.add_argument('--'+mode, dest='entity', action='store_const', const=mode)
    for mode in ('matbase','compiled'):
        variant.add_argument('--'+mode, dest='material', action='store_const', const=mode)
    for mode in ('posbase','pos16'):
        variant.add_argument('--'+mode, dest='position', action='store_const', const=mode)
    parser.add_argument('--menu', action='store_true')
    parser.add_argument('--compare', action='store_true')
    parser.add_argument('cities', nargs='*', default=['BE','BA','BO'])
    args = parser.parse_args()
    if args.sizeprobe and (args.menu or args.compare):
        parser.error('sizeprobe only supports city observations')
    if args.menu:
        menu()
    elif args.compare:
        compare(args.cities,args.quarter,args.rgb565,args.index,args.schedule,args.pv,args.entity,args.material,args.position)
    else:
        combined = []
        for city in args.cities:
            rows = route(city,args.limit,args.quarter,args.rgb565,args.index,args.schedule,args.pv,args.entity,args.material,args.position,args.sizeprobe,args.particles)
            (report_sizes if args.sizeprobe else report)(city,rows)
            combined.extend(rows)
        if len(args.cities)>1:
            (report_sizes if args.sizeprobe else report)('overall',combined)
        if args.sizeprobe:
            slow = [f for f in combined if not f.profile and f.wall>20]
            if slow:
                report_sizes('slow',slow)
