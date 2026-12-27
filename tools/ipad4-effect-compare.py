"""Compare matched emitter passes, separated by scene and particle family."""
import argparse
from dataclasses import replace
from math import ceil
from pathlib import Path
import runpy
from statistics import mean

read = runpy.run_path(str(Path(__file__).with_name('ipad4-world.py')))['read']
matched = runpy.run_path(str(Path(__file__).with_name('ipad4-position-repeat.py')))['matched']


def report(path):
    lines = path.read_text().splitlines()
    mist = any(line.startswith(('city leg SingleA0 ', 'city leg HospitalA0 ', 'city leg SpoutA0 ')) for line in lines)
    tests = {int(line.split()[2]) for line in lines if line.startswith('vent test ')}
    vent = next(iter(tests),0)
    if vent:
        draws = [line for line in lines if line.startswith(f'vent draw {vent} ')]
        if vent==9:
            draws=[tuple(map(int,line.split()[2:])) for line in lines if line.startswith('spread sample ')]
            if len(draws)!=9 or any(i!=n or (n and not expired) or
                    skipped!=(expired if not i or i%4 in (2,3) else 0)
                    for n,(i,expired,skipped) in enumerate(draws)):
                raise ValueError(f'Unexpected per-particle work {draws}')
        if vent==8:
            draws=[line for line in lines if line.startswith('particle path fast=1 ')]
            atlas=1 if 'city map DJ' in lines else 2
            for fast in (0,1):
                if not any(line.startswith(f'particle path fast={fast} ') and f'atlas={atlas} ' in line for line in lines):
                    raise ValueError('Missing paired water or steam shader')
            if any('specialization unavailable' in line for line in lines):
                raise ValueError('Failed particle shader link')
        if len(tests)!=1 or not mist or vent not in range(1,10) or (vent!=1 and not draws):
            raise ValueError('Missing vent test submission')
        if vent in (3,4) and not any(('reduced=1 size='+('1024x768' if vent==3 else '512x384')) in line for line in draws):
            raise ValueError('Particle buffer was not reduced')
        print('Vent test',vent,draws)
    distance = '0' if mist else '60'
    if ({tuple(line.split()[1:5]) for line in lines if line.startswith('retina60 ')}
            != {('2048','1536','1',distance)} or not any(line in ('effects atlas ready 512x288','effects atlas ready 512x352','effects atlas ready 512x864') for line in lines)):
        raise ValueError('Wrong display settings or missing atlas')
    modes = [tuple(map(int,line.split()[2:])) for line in lines if line.startswith('effect pass ')]
    samples = [tuple(map(int,line.split()[2:])) for line in lines if line.startswith('effect sample ')]
    legs = [line.split()[2] for line in lines if line.startswith('city leg ')]
    short = (mist or 'city map SE' in lines) and any(line.startswith('city leg Warm 340 460 1740') for line in lines)
    count, length = (9,160) if short else (15,240)
    city, frames = read(path,skip_bad_profiles=True,short_effects=short,effect_ticks=True)
    if city not in ('BO','BE','SE','DJ','BA') or len(modes)!=count or len(samples)!=count or len(legs)!=count or legs[0]!='Warm':
        raise ValueError('Incomplete route')
    groups = {}
    for i,leg in enumerate(legs):
        if not i:
            continue
        mode = int(leg[-1])
        if modes[i]!=(i,mode) or samples[i][0]!=i:
            raise ValueError(f'Unexpected mode at {leg}')
        groups[leg] = [replace(f,tick=(f.tick-300)%length) for f in frames if f.leg==city+'/'+leg]
    scenes = {'BO':[('Fire',1,0,8)], 'BE':[('Smoke',2,3,9),('Steam',3,7,10)],
              'SE':[('Altar',1,0,8),('Pit',1,0,8)]}
    if mist:
        scenes = {'BA':[('Spout',1,None,None),('Crab',2,17,17)],'BO':[('Hospital',1,10 if vent else 7,10),('Street',1,10 if vent else 7,10)],
                  'DJ':[('Single',2,7,7),('Double',2,7,7)]}
        if city=='DJ' and 'spray atlas ready 1024x1024' not in lines:
            raise ValueError('Missing water atlas')
    rows = {int(line.split('row=')[1].split()[0]) for line in lines if line.startswith('effect draw row=')}
    failed = []
    for scene,slot,original,merged in scenes[city]:
        print(scene)
        if scene=='Spout':
            if 'spray atlas ready 1024x1024' not in lines:
                raise ValueError('Missing fountain ribbon')
        elif not (vent in (8,9) and city=='DJ') and not {original,merged}.issubset(rows):
            failed.append(scene)
            print('Missing baseline or merged submission',sorted(rows))
            continue
        if not summarize(scene,slot,legs,samples,groups,vent):
            failed.append(scene)
    if failed:
        raise ValueError(f'No valid comparison for {failed}')


def equivalent(scene,runs):
    # A stationary rider can have few common tick numbers at very different frame rates.
    # Require the entire two-run position envelope to fit in one inch on each axis.
    fixed = {'Spout':90,'Crab':128,'Hospital':94,'Street':211,'Single':-252,'Double':-865,'Smoke':240, 'Pit':-2300, 'Altar':-1910}
    if scene in fixed:
        frames = runs[0]+runs[1]
        if (min(map(len,runs)) >= 15 and
                all(f.counters['cameraY']==fixed[scene] for f in frames)):
            for axis in ('x','riderY','z'):
                values = [f.counters[axis] for f in frames]
                if max(values)-min(values)>1:
                    return False
            return True
    return matched(runs)


def summarize(scene,slot,legs,samples,groups,vent=0):
    pooled = [[],[]]
    deltas = []
    counts = [0,0]
    for pair in dict.fromkeys(leg[:-1] for leg in legs[1:]):
        if not pair.startswith(scene):
            continue
        runs = [groups[pair+str(mode)] for mode in range(2)]
        hits = samples[legs.index(pair+'1')][slot]
        baseline = samples[legs.index(pair+'0')][slot]
        expected = hits == 0 if vent == 1 else hits > 0
        if not expected or not baseline or not equivalent(scene,runs):
            print(f'Excluded {pair}, quads={baseline}->{hits}, matched={equivalent(scene,runs)}')
            continue
        counts[0] += baseline
        counts[1] += hits
        deltas.append(mean(f.wall for f in runs[1])-mean(f.wall for f in runs[0]))
        for dst,group in zip(pooled,runs):
            dst.extend(group)
        print(pair,'fps',*[round(1000/mean(f.wall for f in group),2) for group in runs],
              'quads',baseline,'->',hits)
    if vent and len(deltas)!=2:
        return False
    if deltas:
        print(f'Faster in {sum(dt<0 for dt in deltas)}/{len(deltas)} matched pairs')
    for name,group,quads in zip(('current','variant') if vent else ('sprites','plumes'),pooled,counts):
        if not group:
            print('No valid pairs')
            return False
        times = sorted(f.wall for f in group)
        print(f'{name} n={len(times)} fps={1000/mean(times):.2f} p95={times[ceil(.95*len(times))-1]:.2f} quads/frame={quads/len(times):.2f}')
    return True


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log',type=Path)
    report(parser.parse_args().log)
