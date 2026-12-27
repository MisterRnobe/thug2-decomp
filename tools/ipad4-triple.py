"""Validate the paired F route and print per-view and per-visit timings."""
import sys
from pathlib import Path
from statistics import mean
from math import isfinite

def require(ok, detail):
    if not ok:
        raise ValueError(detail)

def report(path):
    lines = path.read_text().splitlines()
    require('isolate start F BO' in lines and 'isolate done F 6' in lines, 'Incomplete route')
    require(all(s.split()[4]=='0' for s in lines if s.startswith('retina60 ')), 'Unexpected range')
    views = ['Street', 'Hospital']*3
    keys = [('prepare',0),('replay',0),('normal',0),('replay',1),('normal',1)]
    samples, baseline, finished = {}, {}, set()
    for s in lines:
        if not s.startswith(('isolate snapshot F ', 'isolate finish F ', 'triple ')):
            continue
        row=s.split()
        i=int(row[1] if row[0]=='triple' else row[3])
        fields=dict(t.split('=') for t in row if '=' in t)
        require(int(fields['errors'])==0 and 0<=i<len(views), s)
        if row[1]=='finish':
            require(i not in finished,s)
            finished.add(i)
        elif row[1]=='snapshot':
            require(row[4]==views[i] and fields['pixelDiff']=='0' and int(fields['commands'])>0,s)
            require(fields['w']=='2048' and fields['h']=='1536' and i not in baseline,s)
            baseline[i]=int(fields['draws'])
        else:
            key=(i,row[3],int(fields['present']))
            require(row[2]==views[i] and key not in samples and key[1:] in keys,s)
            require(int(fields['frames'])==32 and int(fields['draws'])==32*baseline[i]>0,s)
            values=tuple(float(fields[k]) for k in ('ms','cpu','drain'))
            require(all(isfinite(v) and v>=0 for v in values) and min(values[:2])>0,s)
            samples[key]=values
    require(len(samples)==30 and len(finished)==len(baseline)==6, 'Missing samples')
    for view in dict.fromkeys(views):
        idx=[i for i,v in enumerate(views) if v==view]
        print(view,'draws/frame',*[baseline[i] for i in idx])
        print('path present wall_ms thread_ms drain_ms | wall_ms by visit')
        for label,swap in keys:
            group=[samples[i,label,swap] for i in idx]
            print(label,swap,*(f'{mean(col):.3f}' for col in zip(*group)), '|',*(f'{v[0]:.2f}' for v in group))

if __name__=='__main__':
    for file in sys.argv[1:]:
        report(Path(file))
