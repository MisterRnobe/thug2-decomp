"""Summarize paired native world shader and raster area tests."""
from math import ceil
from pathlib import Path
from statistics import mean
import runpy
import sys

helpers = runpy.run_path(str(Path(__file__).with_name('ipad4-effect-compare.py')))
modes = {1:'base layer', 2:'flat', 3:'1x1', 4:'flat vs flat 1x1', 5:'half dimensions', 6:'procedural UV',
         7:'original vs shared 1x1 texture', 8:'replicas vs shared 1x1 texture', 9:'simple vertex', 10:'reuse audit', 11:'8 texture units', 12:'8 units single-pass only'}


def report(path):
    lines = path.read_text().splitlines()
    city, frames = helpers['read'](path, short_effects=True, effect_ticks=True)
    tests = [int(s.split()[2]) for s in lines if s.startswith('raster mode ')]
    legs = [s.split()[2] for s in lines if s.startswith('city leg ')]
    samples = [tuple(map(int,s.split()[2:])) for s in lines if s.startswith('raster sample ')]
    if (city!='BO' or len(tests)!=1 or tests[0] not in modes or len(legs)!=9 or
            legs[0]!='Warm' or len(samples)!=9 or any('shader unavailable' in s for s in lines) or
            {tuple(s.split()[1:5]) for s in lines if s.startswith('retina60 ')} != {('2048','1536','1','0')}):
        raise ValueError('Missing Boston raster samples, incorrect display or shader failure')
    test = tests[0]
    binds=[tuple(map(int,s.split()[2:])) for s in lines if s.startswith('raster binds ')]
    reuse=[tuple(map(int,s.split()[1:])) for s in lines if s.startswith('reuse ')]
    if test in (10,11,12):
        if len(reuse)!=len(legs) or any(row[0]!=i or len(row)!=9 for i,row in enumerate(reuse)):
            raise ValueError('Missing reuse samples')
    if test>=7:
        if len(binds)!=len(legs) or any('raster texture failed' in s for s in lines):
            raise ValueError('Missing binding records or GL error')
        for index,(i,total,world,created,failed) in enumerate(binds):
            if i!=index or not 0<=world<=total or not total or failed:
                raise ValueError(f'Bad binding counts {binds[index]}')
    print(modes[test], 'draws, elements, layer draws, multi, variant draws per frame')
    for index,(i,draws,elements,layers,multi,changed) in enumerate(samples):
        active = index==0 or legs[index].endswith('1')
        expected = (multi if test==1 else draws) if active else 0
        if not (i==index and elements>=draws>=layers>=multi>0 and changed==expected):
            raise ValueError(f'Bad raster sample {samples[index]}')
    for scene,letters in [('Hospital','AD'),('Street','BC')]:
        both=[[],[]]
        for letter in letters:
            runs=[[f for f in frames if f.leg==f'BO/{scene}{letter}{mode}'] for mode in range(2)]
            if not helpers['equivalent'](scene,runs):
                raise ValueError(f'Unmatched pair {scene}{letter}')
            print(scene+letter, *(round(1000/mean(f.wall for f in group),2) for group in runs))
            for dst,group in zip(both,runs):
                dst.extend(group)
        totals=[]
        for mode,group in enumerate(both):
            counts=[samples[i][1:] for i,leg in enumerate(legs) if leg.startswith(scene) and leg.endswith(str(mode))]
            times=sorted(f.wall for f in group)
            if binds:
                chosen=[binds[i][1:4] for i,leg in enumerate(legs)
                        if leg.startswith(scene) and leg.endswith(str(mode))]
                print('binds total/world/created',*[round(sum(c)/len(times),2) for c in zip(*chosen)])
            if test in (10,11,12):
                selected=[reuse[i][1:] for i,leg in enumerate(legs)
                          if leg.startswith(scene) and leg.endswith(str(mode))]
                n,a,b,c,d,hits,changes,units=map(sum,zip(*selected))
                if test==10 and mode:
                    if not 0<=a<=b<=c<=d<=n or not n:
                        raise ValueError('Invalid LRU counters')
                    print('LRU 1/2/4/8 %',*[round(100*k/n,2) for k in (a,b,c,d)])
                if test in (11,12):
                    if bool(changes)!=bool(mode) or bool(hits)!=bool(mode):
                        raise ValueError('Texture pool inactive or leaked into control')
                    print('hits/sampler changes/activeTexture',*[round(k/len(times),2) for k in (hits,changes,units)])
            plain=[f for f in group if not f.profile]
            rates=[sum(c)/len(times) for c in zip(*counts)]
            totals.append(rates)
            if any(f.counters['blocked'] for f in group):
                raise ValueError('Blocked draws')
            print(scene,mode,len(times),[round(x,1) for x in rates],
                  'fps %.2f ms %.3f p95 %.2f plain %.3f thread %.3f world %.3f swap %.3f' %
                  (1000/mean(times),mean(times),times[ceil(.95*len(times))-1],
                   mean(f.wall for f in plain),mean(f.cpu for f in plain),mean(f.world for f in plain),
                   mean(f.counters['swap_ms'] for f in plain)))
        if any(abs(a-b)>.03*a for a,b in zip(totals[0][:4],totals[1][:4])):
            raise ValueError('World draw or geometry counts differ by over 3%')


if __name__=='__main__':
    report(Path(sys.argv[1]))
