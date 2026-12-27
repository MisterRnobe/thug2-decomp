"""Summarise the fixed camera BO.probe log, pairing each test with both neighbouring controls."""
import csv,sys,math
from pathlib import Path
from statistics import mean,median
from collections import defaultdict
names='control late_off bias_off base_layer no_shadows far_off flat tiny near_late_off far_late_off no_offset late_bias_off opaque_bias_off far_bias_off shared_1px separate_1px late_nonbias_off late_flat late_blend_off'.split()
cols='block mode valid pre draw swap select opaque late issued visible lateVisible shadows draws elements multi changed blocked'.split()
for p in map(Path,sys.argv[1:]):
    groups=defaultdict(list)
    for line in p.read_text().splitlines():
        if not line.startswith('probe frame '):continue
        values=list(map(float,line.split()[2:]))
        assert len(values)==len(cols)
        r=dict(zip(cols,values))
        assert r['valid'] and r['blocked']==0
        r['ms']=r['pre']+r['draw']+r['swap']
        groups[int(r['block'])].append(r)
    assert len(groups)==19 and all(len(g)==94 for g in groups.values()),[(k,len(v)) for k,v in groups.items()]
    def stats(rows):
        result={k:mean(r[k] for r in rows) for k in cols[3:]+['ms']}
        result.update(fps=1000/result['ms'],median=median(r['ms'] for r in rows),p95=sorted(r['ms'] for r in rows)[math.ceil(.95*len(rows))-1])
        return result
    print(p.stem)
    results=[]
    for i,rows in sorted(groups.items()):
        mode=int(rows[0]['mode'])
        assert all(r['mode']==mode for r in rows)
        assert mode in ((i+1)//2,9+(i+1)//2) if i%2 else mode==0
        m=stats(rows)
        b=stats(groups[i-1]+groups[i+1]) if i%2 else m
        results.append(dict(block=i,test=names[mode],**m,baseline_fps=b['fps'],saved=b['ms']-m['ms'],gain=m['fps']-b['fps']))
    with p.with_suffix('.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=results[0])
        writer.writeheader()
        writer.writerows(results)
    control=stats([r for i,g in groups.items() if not i%2 for r in g])
    print("controls",*[round(v['fps'],1) for v in results[::2]])
    keys='fps saved gain pre draw swap opaque late issued lateVisible shadows multi'.split()
    print('test',*keys)
    for v in [dict(test='control',saved=0,gain=0,**control)]+results[1::2]:
        print(v['test'],*[round(v[k],2) for k in keys])
