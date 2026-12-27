import csv,statistics as st
from pathlib import Path
from collections import defaultdict
main=['restart_swamp.bin','restart_natchez.bin','restart_church.bin','CTF_Restart_Yellow.bin']
def read(p):
 with open(p) as f:
  return {(r['file'],*(int(r[x]) for x in ('pvs','far','width','strict','hiz','neon'))):r for r in csv.DictReader(f)}
data=read('result.csv')
repeat=read('repeat.csv')
host=read('host.csv')
assert len(data)==1440 and len(repeat)==384
for ref in (host,repeat):
 print('different signatures',sum(data[k]['signature']!=v['signature'] for k,v in ref.items()))
print('NEON mismatches',sum(data[k[:-1]+(0,)]['signature']!=v['signature'] for k,v in data.items()))
def time(k):
 return st.mean(float(d[k]['median_ms']) for d in (data,repeat))
with open('summary.csv','w') as f:
 w=csv.writer(f)
 w.writerow('pvs far width strict hiz neon mean_ms mean_p95_ms removed4 bad15 pixels15 unknown15 swamp natchez church yellow'.split())
 for par in sorted(set(k[1:] for k in data)):
  keys=[(s,*par) for s in main]
  extra=[r for k,r in data.items() if k[1:]==par]
  w.writerow([*par,round(st.mean(time(k) for k in keys),4),round(st.mean(float(d[k]['p95_ms']) for d in (data,repeat) for k in keys),4),sum(int(data[k]['removed']) for k in keys),*(sum(int(r[x]) for r in extra) for x in ('bad','pixels','unknown')),*(data[k]['removed'] for k in keys)])
for s in main:
 for hz in (0,1):
  k=(s,1,1,128,0,hz,1)
  print(s,hz,*(data[k][x] for x in ('boxes','triangles','zero','removed','bad','median_ms','raster_ms','build_ms','query_ms')),repeat[k]['median_ms'])
