"""Validate the Boston G experiment and join the offline index to visible far meshes."""
from collections import Counter, defaultdict
from pathlib import Path
from statistics import mean
import csv, sys, math

labels = ('full','lighting','green_water','rails','roads','buildings','props','other','unmapped','all_far','range60','office','library','church','statehouse','other_buildings')

def require(ok, msg):
    if not ok:
        raise ValueError(msg)

def report(log, catalog):
    lines = log.read_text().splitlines()
    require('isolate start G BO' in lines and 'isolate done G 6' in lines, 'Incomplete G route')
    with catalog.open() as f:
        rows = list(csv.DictReader(f))
    require(len(rows)==3973, 'Unexpected Boston build')
    views=['Street','Hospital']*3
    tests=defaultdict(list)
    items=defaultdict(list)
    snapshots, finished={},set()
    for line in lines:
        if line.startswith('isolate snapshot G '):
            fields=line.split()
            i=int(fields[3])+1
            r=dict(v.split('=') for v in fields[5:])
            require(r['errors']==r['pixelDiff']=='0' and r['w']=='2048' and r['h']=='1536',line)
            require(fields[4]==views[i-1] and i not in snapshots,line)
            snapshots[i]=int(r['draws'])
        elif line.startswith('isolate finish G '):
            require(line.endswith('errors=0'),line)
            finished.add(int(line.split()[3])+1)
        elif line.startswith('far item '):
            i,group,index,late,slot=map(int,line.split()[2:])
            require(1<=group<len(labels) and (index==-1 if group==8 else 0<=index<len(rows) and rows[index]['group']==labels[group]),line)
            items[i,group].append((index,late,slot))
        elif line.startswith('far test '):
            _,_,i,view,group,count,draws,skip,wall,cpu,drain,errors=line.split()
            i,group,count=map(int,(i,group,count))
            require(count==24 and view==views[i-1] and errors=='0',line)
            stats=(float(wall),float(cpu),int(draws)/count,int(skip)/count,float(drain))
            require(all(math.isfinite(v) and v>=0 for v in stats) and min(stats[:3])>0,line)
            tests[i,group].append(stats)
    require(finished==set(snapshots)==set(range(1,7)), 'Missing snapshots')
    require(len(tests)==96, 'Missing group')
    with log.with_suffix('.csv').open('w') as f:
        writer=csv.writer(f)
        writer.writerow(['visit','view','group','row','late','slot','sector','name','material','faces'])
        for (i,g),matches in sorted(items.items()):
            for index,late,slot in matches:
                r=rows[index] if index>=0 else {}
                writer.writerow([i,views[i-1],labels[g],index,late,slot,*[r.get(k,'') for k in ('sector','name','material','faces')]])
    for view in dict.fromkeys(views):
        ids=[i+1 for i,v in enumerate(views) if v==view]
        print(view,'averages, positive delta means faster')
        print('omitted meshes late faces calls wall_ms cpu_ms saved_ms saved_cpu_ms | saved_ms by visit')
        for g,label in enumerate(labels):
            values=[]
            for i in ids:
                pairs=tests[i,g]
                require(len(pairs)==(2 if not g else 1), (i,g))
                wall,cpu,calls,skip,_=map(mean,zip(*pairs))
                a,b,base,_,_=map(mean,zip(*tests[i,0]))
                require(base==snapshots[i],(i,base,snapshots[i]))
                tags = list(range(11,16)) if g==5 else [g]
                if g==9:
                    tags=[1,2,3,4,6,7,8,11,12,13,14,15]
                subset=[row for tag in tags for row in items[i,tag]]
                require(skip==len(subset),(i,g,skip,len(subset)))
                late=sum(row[1] for row in subset)
                faces=sum(int(rows[j]['faces']) for j,_,_ in subset if j>=0)
                values.append((skip,late,faces,calls,wall,cpu,a-wall,b-cpu))
            print(label,*(round(mean(c),2) for c in zip(*values)), '|',*(round(v[-2],2) for v in values))
    print('Visible far meshes and sector names:',log.with_suffix('.csv'))

if __name__=='__main__':
    report(Path(sys.argv[1]),Path(sys.argv[2]))
