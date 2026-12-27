"""Summarize paired NO route legs and independent fixed-camera tests."""
import csv,statistics,math,sys
from pathlib import Path
p=Path(sys.argv[1])
legs=[];frozen=[];pairs={}
for line in p.read_text(errors='replace').splitlines():
    a=line.split()
    if line.startswith('seven pose '):
        name=a[2].removeprefix('Freeze_Inventory_')
        times=[[],[]];calls=[[],[]];diff={}
    if line.startswith('inventory diff '):diff[a[2]]=int(a[3])
    if line.startswith('cube frozen '):checks,hits,removed=map(int,a[2:])
    if line.startswith('inventory timing '):
        times[int(a[2])].append(float(a[3]));calls[int(a[2])].append(int(a[4]))
    if line.startswith('inventory done '):
        assert int(a[2])==0
        frozen.append(dict(name=name,hits=hits,checks=checks,**diff,base_ms=statistics.mean(times[0]),pvs_ms=statistics.mean(times[1]),base_calls=statistics.mean(calls[0]),pvs_calls=statistics.mean(calls[1])))
    if line.startswith('tour leg '):
        idx=int(a[2]);mode=int(a[3])
        record=dict(name=a[4],start=tuple(map(float,a[5:8])),end=tuple(map(float,a[8:11])),frames=int(a[11]),fps=float(a[12]),worst=float(a[13]),calls=int(a[15]),slow=int(a[-1]))
        pairs[idx,mode]=record
    if line.startswith('cube leg ') and mode:
        assert idx==int(a[2])
        base=pairs[idx,0];test=pairs[idx,1]
        assert base['name']==test['name']
        legs.append(dict(name=test['name'],base=base['fps'],pvs=test['fps'],delta=round(test['fps']-base['fps'],2),base_calls=base['calls'],pvs_calls=test['calls'],attempts=int(a[3]),hits=int(a[4]),removed=int(a[5]),start_m=round(math.dist(base['start'],test['start'])*.0254,2),end_m=round(math.dist(base['end'],test['end'])*.0254,2)))
for name,rows in [('frozen',frozen),('legs',legs)]:
    if rows:
        with p.with_suffix('.'+name+'.csv').open('w') as f:
            w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
if legs:
    print('paired legs',len(legs),'mean FPS',*(round(statistics.mean(r[k] for r in legs),2) for k in ('base','pvs')))
    print('coverage',sum(r['hits'] for r in legs),sum(r['attempts'] for r in legs))
    print('largest path delta',max(r['end_m'] for r in legs))
