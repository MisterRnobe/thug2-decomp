"""Report the DJ water diagnostic and check the rider follows comparable paths."""
import argparse
from dataclasses import replace
from math import ceil
from pathlib import Path
import runpy
import re
from statistics import mean

read = runpy.run_path(str(Path(__file__).with_name('ipad4-world.py')))['read']
matched = runpy.run_path(str(Path(__file__).with_name('ipad4-position-repeat.py')))['matched']


def report(path):
    lines = path.read_text().splitlines()
    markers = {s.split()[2] for s in lines if s.startswith('water script ') and s.endswith('started=1')}
    if markers != {'DJ_Spray'+suffix for suffix in ('','1','2','3','4')}:
        raise ValueError(f'Incomplete valve scripts: {markers}')
    if {tuple(s.split()[1:5]) for s in lines if s.startswith('retina60 ')}!={('2048','1536','1','60')}:
        raise ValueError('Expected Retina Direct at 60 m')
    modes = {s.split(' particles ')[1].split()[0] for s in lines if s.startswith('scene ') and ' particles ' in s}
    density = [tuple(map(int,s.split()[2:])) for s in lines if s.startswith('water density ')]
    legs = [s.split()[2] for s in lines if s.startswith('city leg ')]
    variants = (0,6,12) if "Dam0" in legs else (1,6,12)
    layers = [tuple(map(int,s.split()[2:])) for s in lines if s.startswith('water layer ')]
    mobile = [tuple(map(int,s.split()[2:])) for s in lines if s.startswith('water mobile ')]
    flip = [tuple(map(int,s.split()[2:])) for s in lines if s.startswith('water flip ')]
    if flip:
        if density or layers or mobile or 'spray atlas ready 1024x1024' not in lines:
            raise ValueError('Invalid flipbook run')
        density = flip
        print('0=classic, 6=flipbook, 12=wide flipbook')
    if mobile and layers:
        raise ValueError('Mixed layer experiments')
    layers = mobile or layers
    if layers:
        if density or any({0:0,6:1,12:2}.get(n)!=mode for _,n,mode in layers):
            raise ValueError('Wrong layer assignment')
        density = [(i,n) for i,n,_ in layers]
        print('0=all, 6=ribbons alone, 12=' + ('mobile' if mobile else 'all except ParticleBox01_Start'))
    if modes!={'limited'} or density!=[(i,int(re.fullmatch(r'[A-Za-z]+(0|1|6|12)',name)[1])) for i,name in enumerate(legs)]:
        raise ValueError('Wrong water variant')
    excluded = set()
    city,frames = read(path,skip_bad_profiles=True,excluded=excluded)
    if city!='DJ':
        raise ValueError('Expected DJ')
    pooled = {n:[] for n in variants}
    for section in ('Dam','Mid','Low','Repeat','Close'):
        groups = [[f for f in frames if f.leg==f'DJ/{section}{n}'] for n in variants]
        if not all(groups):
            raise ValueError('Missing leg')
        if layers:
            ribbons = groups[1]
            if any(f.counters['fallbackQuads'] or f.counters['particleQuads']%12 or
                   f.counters['particleQuads']!=f.counters['sprites'] for f in ribbons):
                raise ValueError('Unexpected particle geometry in ribbons-only pass')
            if section in ('Dam','Repeat','Close') and not any(f.counters['particleQuads'] for f in ribbons):
                raise ValueError('No ribbons at dam')
        bad = [g[0].leg for g in groups if g[0].leg in excluded]
        if bad:
            print(f'Skipping entire {section} comparison due to invalid coverage in {bad}')
            continue
        paths = [[replace(f,tick=(f.tick-300)%240) for f in g] for g in groups]
        comparable = all(matched([paths[0],other]) for other in paths[1:])
        if not comparable:
            print(f'Excluding {section} from totals due to trajectory mismatch')
        for n,g,route in zip(variants,groups,paths):
            if comparable and section in ('Dam','Repeat','Close'):
                pooled[n].extend(g)
            valid = matched([paths[0],route])
            plain = [f for f in g if not f.profile]
            wall = sorted(f.wall for f in plain)
            def avg(key):
                return mean(f.counters[key] for f in plain)
            print(f'{section:5s} {n:2d} matched={valid} n={len(wall)} fps={1000/mean(wall):.2f} '
                  f'p95={wall[ceil(.95*len(wall))-1]:.2f} sprites={avg("sprites"):.1f} '
                  f'quads={avg("particleQuads"):.1f} fallback={avg("fallbackQuads"):.1f} '
                  f'cpu={mean(f.cpu for f in plain):.2f} swap={mean(f.phase[-1] for f in plain):.2f} '
                  f'pos={avg("x"):.0f},{avg("riderY"):.0f},{avg("z"):.0f}')


    for n,group in pooled.items():
        if not group:
            raise ValueError('No matching dam runs')
        for label,sample in [('all',group),('plain',[f for f in group if not f.profile]),
                             ('inside',[f for f in group if 1400<f.counters['z']<2100])]:
            wall = sorted(f.wall for f in sample)
            print(f'dam {n:2d} {label} n={len(wall)} fps={1000/mean(wall):.2f} '
                  f'p95={wall[ceil(.95*len(wall))-1]:.2f} worst={wall[-1]:.2f}')


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log',type=Path)
    report(parser.parse_args().log)
