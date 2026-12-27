"""Validate the Boston I route and compare full, flat and textured buildings."""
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
    loaded = [line for line in lines if line.startswith("facades loaded ")]
    require(len(loaded)==1 and loaded[0] in ("facades loaded 1024 280", "facades loaded 2048 280"), loaded)
    print(loaded[0])
    haze = "facades haze 52 145 48" in lines
    labels = ('full','textured','haze') if haze else ('full','flat','textured')
    require('isolate start I BO' in lines and 'isolate done I 6' in lines, 'Incomplete I route')
    relief = any(line.startswith('relief loaded ') for line in lines)
    qem = any(line.startswith('qem loaded ') for line in lines)
    detail = {}
    if relief:
        require(haze, 'No haze in relief comparison')
        labels = ('full','edge+haze','qem+haze') if qem else ('full','boxes+haze','lod+haze')
    resident = [line.split() for line in lines if line.startswith("resident loaded ")]
    if resident:
        require(qem and len(resident)==1, resident)
        labels=('full','qem-client','qem-gpu')
        uploads=[tuple(map(int,l.split()[2:])) for l in lines if l.startswith('resident upload ')]
        require(len(uploads)==6, uploads)
        print('VBO vertices, EBO indices by visit', uploads)
    views = ['Street', 'Hospital'] * 3
    scenes, samples, checks, finished = {}, defaultdict(list), {}, set()
    affected = Counter()
    for line in lines:
        if line.startswith('isolate snapshot I '):
            row = line.split()
            i = int(row[3])+1
            r = dict(v.split('=') for v in row[5:])
            require(r['errors'] == r['pixelDiff'] == '0' and r['w']=='2048' and r['h']=='1536', line)
            require(row[4]==views[i-1] and i not in checks, line)
            checks[i] = int(r['draws'])
        elif line.startswith('isolate finish I '):
            require(line.endswith('errors=0'), line)
            finished.add(int(line.split()[3])+1)
        elif line.startswith('far item '):
            _, _, i, group, index, late, slot = line.split()
            require(int(index)>=0, line)
            if int(group)>=11:
                affected[int(i)]+=1
        elif line.startswith('relief scene '):
            i,near,mid,far,kept,tris,boxes=map(int,line.split()[2:])
            require(near+mid+far==affected[i] and tris>0 and i not in detail,line)
            detail[i]=(near,mid,far,kept,tris,boxes)
        elif line.startswith('box scene '):
            _, _, i, view, boxes, baseline = line.split()
            i = int(i)
            require(view==views[i-1] and int(baseline)==checks[i] and i not in scenes, line)
            scenes[i]=int(boxes)
        elif line.startswith('box test '):
            _, _, i, mode, n, draws, skip, extra, wall, cpu, drain, errors = line.split()
            i,mode,n=int(i),int(mode),int(n)
            require(n==32 and errors=='0' and mode in (0,1,2), line)
            require(int(extra)==n*(mode!=0) and int(skip)==n*(affected[i] if mode else 0), line)
            stats=(int(draws)/n,float(wall),float(cpu),float(drain))
            require(all(math.isfinite(x) and x>=0 for x in stats) and min(stats[:3])>0, line)
            samples[i,mode].append(stats)
    require(finished==set(checks)==set(scenes)==set(range(1,7)), 'Missing visit')
    for i in checks:
        if relief:
            if resident:
                require(detail[i][-1]==detail[i][-2] and
                        uploads[i-1]==(i,int(resident[0][2]) if i==1 else 0,3*detail[i][-1]), i)
            require(detail[i][-1]>0 if qem else detail[i][-1]==12*scenes[i],i)
            print(i, 'LOD1 LOD2 LOD3 original client_tris gpu_tris' if resident else 'LOD1 LOD2 LOD3 original edge_tris qem_tris' if qem else 'LOD1 LOD2 LOD3 original tris boxes_tris', *detail[i])
        require(0<scenes[i]<=affected[i], i)
        for m in range(3):
            require(len(samples[i,m])==2,i)
            require(samples[i,m][0][0]==samples[i,m][1][0],(i,m,samples[i,m]))
        require(samples[i,0][0][0]==checks[i] and samples[i,1][0][0]==samples[i,2][0][0], i)
    for view in dict.fromkeys(views):
        ids=[i for i in scenes if views[i-1]==view]
        print(view,'meshes:',*[affected[i] for i in ids],'boxes:',*[scenes[i] for i in ids])
        print('mode calls wall_ms cpu_ms drain_ms fps | wall_ms per visit')
        for mode,label in enumerate(labels):
            visits=[list(map(mean,zip(*samples[i,mode]))) for i in ids]
            row=list(map(mean,zip(*visits)))
            print(label,*(round(x,3) for x in row),round(1000/row[1],2),'|',*(round(v[1],3) for v in visits))


if __name__=='__main__':
    report(Path(sys.argv[1]))
