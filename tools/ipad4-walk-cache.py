"""Read a BO.cache five-lap log and compare matching camera slots."""
import csv
import math
import sys
from pathlib import Path
from statistics import mean
from collections import defaultdict

fields = 'lap tick goal x y z cx cy cz pre draw swap select opaque late issued sprites visible lateVisible replaced changes bytes'.split()
logs = Path(sys.argv[1])
laps = defaultdict(list)
totals = {}
audit = {}
for line in logs.read_text().splitlines():
    if line.startswith('walkframe '):
        p = line.split()
        assert len(p) == len(fields) + 2
        row = dict(zip(fields, map(float,p[1:-1])))
        row['ms'] = row['pre'] + row['draw'] + row['swap']
        row['slot'] = int(row['tick']) // 3
        assert row['ms'] > 0
        laps[int(row['lap'])].append(row)
    if line.startswith('walk lap '):
        p = line.split()
        assert p[-2:] == ['0','0']
        totals[int(p[2])] = int(p[4]),float(p[5])
    if line.startswith('cache lap '):
        print(line)
        p = line.split()
        audit[int(p[2])] = dict(zip(p[3::2],map(int,p[4::2])))

def stats(rows):
    t = sorted(r['ms'] for r in rows)
    return dict(n=len(t), fps=round(1000/mean(t),3),p95=round(t[math.ceil(.95*len(t))-1],3),
                **{k:round(mean(r[k] for r in rows),4) for k in 'ms pre draw swap select opaque late issued visible replaced'.split()})

def write(name,rows):
    with logs.with_name(name+'.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=rows[0])
        writer.writeheader()
        writer.writerows(rows)

def show(label,rows):
    print(label, *(str(k)+'='+str(v) for k,v in stats(rows).items()))

views = defaultdict(lambda:defaultdict(list))
for i in range(5):
    rows = laps[i]
    n,ms = totals[i]
    assert n == len(rows) and abs(sum(r['ms'] for r in rows)-ms)<100
    show(i,rows)
    if i in (2,3):
        assert audit[i]['hits']+audit[i]['misses']==n
    if i:
        for r in rows:
            views[r['slot']][i].append(r)
write('frames',[r for a in laps.values() for r in a])
write('laps',[dict(lap=i,**stats(laps[i]),**audit[i]) for i in range(5)])
# Give every slot the same weight. Discard different camera positions or
# different receiver / replacement counts across the four timed passes.
paired=[]
for slot,l in sorted(views.items()):
    if len(l)!=4:
        continue
    sig={tuple(r[k] for k in ('cx','cy','cz','visible','replaced')) for a in l.values() for r in a}
    if len(sig)!=1:
        continue
    for i in (1,2,3,4):
        a=l[i]
        paired.append(dict(slot=slot,lap=i,goal=int(a[0]['goal']),x=a[0]['x'],z=a[0]['z'],**stats(a)))
print('matched slots',len(paired)//4,'of',len(views))
if not paired:
    sys.exit('no common slots')
write('matched',paired)
for label,keep in [('all',lambda r:True),('street',lambda r:r['goal']==1 and r['x']<-500),
                   ('harbor exit',lambda r:19<=r['goal']<=24)]:
    for key in [(1,4),(2,),(3,)]:
        rows=[r for r in paired if r['lap'] in key and keep(r)]
        if rows:
            show((label,key),rows)
