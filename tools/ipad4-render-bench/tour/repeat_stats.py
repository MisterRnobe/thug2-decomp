"""One row per repeated location. Never pool repeat frames with initial sweep."""
from pathlib import Path
import csv,sys,statistics
root=Path(sys.argv[1])
def read(d):
 with (root/d/'pairs.csv').open() as f:
  return list(csv.DictReader(f))
def key(r):return r['city'],r['name'],r['route']
original={key(r):r for r in read('run')}
groups={}
for r in read('retest/run'):
 groups.setdefault(key(r),[]).append(r)
rows=[]
for k,raw in groups.items():
 valid=[r for r in raw if int(r['fps_ok'])]
 def values(s):return [float(r[s]) for r in valid]
 def med(s):return round(statistics.median(values(s)),2) if valid else ''
 assert len(raw)==4
 x=original[k]
 row=dict(city=k[0],name=k[1],initial=x['opt'],initial_ok=x['fps_ok'],matched=len(valid),base=med('base'),opt=med('opt'),delta=med('delta'),under55=sum(v<55 for v in values('opt')),under50=sum(v<50 for v in values('opt')),calls0=med('calls0'),calls1=med('calls1'),samples=' / '.join(str(v) for v in values('opt')),route=k[2])
 rows.append(row)
rows.sort(key=lambda r:r['opt'] or 999)
with (root/'retest/run/repeats.csv').open('w') as f:
 w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
for r in rows: print(*list(r.values())[:-1])
