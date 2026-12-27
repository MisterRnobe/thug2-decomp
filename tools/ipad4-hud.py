"""Validate the paired Boston renderer tests and summarize both orders."""
from pathlib import Path
from statistics import mean
from math import ceil
import runpy
import sys

helpers = runpy.run_path(str(Path(__file__).with_name('ipad4-effect-compare.py')))


def report(path, layer_cpu=False, geometry=False, state_batch=False, atlas=False, sectors=False):
    marker = "layercpu sample " if layer_cpu else "hud sample "
    if geometry:
        marker = "geomcpu sample "
    if state_batch:
        marker = "statebatch sample "
    if atlas:
        marker = "worldatlas sample "
    if sectors:
        marker = "sectors sample "
    lines = path.read_text().splitlines()
    city, frames = helpers['read'](path, skip_bad_profiles=True, short_effects=True, effect_ticks=True)
    samples = [tuple(map(int,line.split()[2:])) for line in lines if line.startswith(marker)]
    legs = [line.split()[2] for line in lines if line.startswith('city leg ')]
    if (city!='BO' or len(samples)!=9 or len(legs)!=9 or legs[0]!='Warm'
            or any('HUD variant' in line or 'shader unavailable' in line for line in lines)
            or {tuple(line.split()[1:5]) for line in lines if line.startswith('retina60 ')}
               != {('2048','1536','1','0')}):
        raise ValueError('Missing paired Boston test, incorrect display or shader failure')
    if sectors:
        for index,(i,groups,saved,extra,draws,faces,rejected) in enumerate(samples):
            active = index==0 or legs[index].endswith('1')
            if (i!=index or min(draws,faces)<=0 or not 0<=groups<=saved or
                    not 0<=3*extra<=faces or (not active and any((groups,saved,extra,rejected)))):
                raise ValueError(f'Unexpected sector counts {samples[index]}')
        print('per frame: groups savedSubmits extraFaces staticDraws staticFaces rejected')
    elif atlas:
        for index,(i,candidates,mapped,draws,packed,binds) in enumerate(samples):
            active = index==0 or legs[index].endswith('1')
            if (i!=index or min(candidates,draws,binds)<=0 or not 0<=mapped<=candidates
                    or not 0<=packed<=draws or bool(mapped)!=active or bool(packed)!=active):
                raise ValueError(f'Unexpected world atlas counts {samples[index]}')
        print('per frame: candidates mapped staticDraws atlasDraws bindTexture')
    elif state_batch:
        for index,(i,units,textures,draws,bridges,gathered) in enumerate(samples):
            active = index==0 or legs[index].endswith('1')
            if (i!=index or min(units,textures,draws)<=0 or (bridges and not active)
                    or bool(bridges)!=bool(gathered)):
                raise ValueError(f'Unexpected batching counts {samples[index]}')
        print('per frame: activeTexture bindTexture layerDraws merges gatheredIndices')
    elif geometry:
        for index,(i,submitted,bypassed,batches,direct,indices,borrowed) in enumerate(samples):
            active = index==0 or legs[index].endswith('1')
            if (i!=index or not submitted or not batches or not indices or
                    any(not 0<=value<=total or bool(value)!=active for value,total in
                        [(bypassed,submitted),(direct,batches),(borrowed,indices)])):
                raise ValueError(f'Unexpected geometry counts {samples[index]}')
        print('bypass %, direct batches %, borrowed indices %')
    elif layer_cpu:
        for index,(i,resets,skipped,draws,reused,size) in enumerate(samples):
            active = index==0 or legs[index].endswith('1')
            if (i!=index or not size or not draws or not 0<=reused<=draws
                    or not 0<=skipped<=resets or bool(skipped)!=active):
                raise ValueError(f'Unexpected cache counts {samples[index]}')
        print('invalidations skipped draws reused (per tick), cache bytes')
    else:
        for index,(i,generic,textured,masked,solid,controls,fast) in enumerate(samples):
            active = index==0 or legs[index].endswith('1')
            if (i!=index or not controls or fast!=(controls if active else 0)
                    or bool(textured+masked+solid)!=active or not (generic+textured+masked+solid)):
                raise ValueError(f'Unexpected shader counts {samples[index]}')
        print('generic texture mask solid pages fastPages')
    for scene,letters in [('Hospital','AD'),('Street','BC')]:
        both=[[],[]]
        for letter in letters:
            runs=[[f for f in frames if f.leg==f'BO/{scene}{letter}{mode}'] for mode in range(2)]
            if not helpers['equivalent'](scene,runs):
                raise ValueError(f'Unmatched pair {scene}{letter}')
            print(scene+letter, *(round(1000/mean(f.wall for f in group),2) for group in runs))
            for dst,group in zip(both,runs):
                dst.extend(group)
        for mode,group in enumerate(both):
            counts=[samples[i][1:] for i,leg in enumerate(legs) if leg.startswith(scene) and leg.endswith(str(mode))]
            times=sorted(f.wall for f in group)
            if state_batch or atlas or sectors:
                prof=[f.profile for f in group if f.profile]
                plain=[f for f in group if not f.profile]
                rates=[round(sum(c)/len(times),2) for c in zip(*counts)]
                print(scene,mode,rates,
                      'fps %.2f p95 %.2f thread %.3f world %.3f state %.3f layers %.3f calls %.1f' %
                      (1000/mean(times),times[ceil(.95*len(times))-1],mean(f.cpu for f in plain),
                       mean(f.world for f in plain),mean(p['state'][0] for p in prof),
                       mean(p['layers'][0] for p in prof),mean(f.counters['calls'] for f in group)))
                continue
            if geometry:
                prof=[f.profile for f in group if f.profile]
                plain=[f for f in group if not f.profile]
                n,b,d,s,t,u=map(sum,zip(*counts))
                print(scene,mode,round(100*b/n,1),round(100*s/d,1),round(100*u/t,1),
                      'fps %.2f p95 %.2f thread %.3f world %.3f geometry %.3f drawStatic %.3f' %
                      (1000/mean(times),times[ceil(.95*len(times))-1],mean(f.cpu for f in plain),
                       mean(f.world for f in plain),mean(p['geometry'][0] for p in prof),
                       mean(p['drawStatic'][0] for p in prof)))
                continue
            if layer_cpu:
                profiles=[f.profile for f in group if f.profile]
                per_tick=[round(sum(c)/240,2) for c in list(zip(*counts))[:4]]
                print(scene,mode,per_tick,counts[0][-1],len(times),
                      'fps %.2f p95 %.2f thread %.3f world %.3f layers %.3f drawLayer %.3f' %
                      (1000/mean(times),times[ceil(.95*len(times))-1],mean(f.counters['thread_ms'] for f in group),
                       mean(f.world for f in group),mean(p['layers'][0] for p in profiles),
                       mean(p['drawLayer'][0] for p in profiles)))
                continue
            print(scene,mode,tuple(map(sum,zip(*counts))),len(times),
                  'fps %.2f p95 %.2f cpu %.3f hud %.3f swap %.3f' %
                  (1000/mean(times),times[ceil(.95*len(times))-1],mean(f.cpu for f in group),
                   mean(f.phase[5] for f in group),mean(f.phase[-1] for f in group)))


if __name__=='__main__':
    report(Path(sys.argv[1]), '--layercpu' in sys.argv[2:], '--geomcpu' in sys.argv[2:], '--statebatch' in sys.argv[2:], '--worldatlas' in sys.argv[2:], '--sectors' in sys.argv[2:])
