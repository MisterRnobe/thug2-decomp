"""Validate the Boston H route and compare full, boxed and hidden buildings."""
from collections import defaultdict, Counter
from statistics import mean
from pathlib import Path
import math
import sys


def require(ok, row):
    if not ok:
        raise ValueError(row)


def report(path):
    lines = path.read_text().splitlines()
    require('isolate start H BO' in lines and 'isolate done H 6' in lines, 'Incomplete H route')
    views = ['Street', 'Hospital'] * 3
    scenes, samples, checks, finished = {}, defaultdict(list), {}, set()
    affected = Counter()
    for line in lines:
        if line.startswith('isolate snapshot H '):
            row = line.split()
            i = int(row[3])+1
            r = dict(v.split('=') for v in row[5:])
            require(r['errors'] == r['pixelDiff'] == '0' and r['w']=='2048' and r['h']=='1536', line)
            require(row[4]==views[i-1] and i not in checks, line)
            checks[i] = int(r['draws'])
        elif line.startswith('isolate finish H '):
            require(line.endswith('errors=0'), line)
            finished.add(int(line.split()[3])+1)
        elif line.startswith('far item '):
            _, _, i, group, index, late, slot = line.split()
            require(int(index)>=0, line)
            if int(group)>=11:
                affected[int(i)]+=1
        elif line.startswith('box scene '):
            _, _, i, view, boxes, baseline = line.split()
            i = int(i)
            require(view==views[i-1] and int(baseline)==checks[i] and i not in scenes, line)
            scenes[i]=int(boxes)
        elif line.startswith('box test '):
            _, _, i, mode, n, draws, skip, extra, wall, cpu, drain, errors = line.split()
            i,mode,n=int(i),int(mode),int(n)
            require(n==32 and errors=='0' and mode in (0,1,2), line)
            require(int(extra)==n*(mode==1) and int(skip)==n*(affected[i] if mode else 0), line)
            stats=(int(draws)/n,float(wall),float(cpu),float(drain))
            require(all(math.isfinite(x) and x>=0 for x in stats) and min(stats[:3])>0, line)
            samples[i,mode].append(stats)
    require(finished==set(checks)==set(scenes)==set(range(1,7)), 'Missing visit')
    for i in checks:
        require(0<scenes[i]<=affected[i], i)
        for m in range(3):
            require(len(samples[i,m])==2,i)
            require(samples[i,m][0][0]==samples[i,m][1][0],(i,m,samples[i,m]))
        require(samples[i,0][0][0]==checks[i] and samples[i,1][0][0]==samples[i,2][0][0]+1, i)
    for view in dict.fromkeys(views):
        ids=[i for i in scenes if views[i-1]==view]
        print(view,'meshes:',*[affected[i] for i in ids],'boxes:',*[scenes[i] for i in ids])
        print('mode calls wall_ms cpu_ms drain_ms fps | wall_ms per visit')
        for mode,label in enumerate(('full','boxes','hidden')):
            visits=[list(map(mean,zip(*samples[i,mode]))) for i in ids]
            row=list(map(mean,zip(*visits)))
            print(label,*(round(x,3) for x in row),round(1000/row[1],2),'|',*(round(v[1],3) for v in visits))


if __name__=='__main__':
    report(Path(sys.argv[1]))
