"""Summarize actual matched route legs and preserve all exceptions."""
import csv,math,sys,statistics as st,collections,json
from pathlib import Path
d=Path(sys.argv[1])
def save(name,rs):
 if not rs:return
 with (d/name).open('w') as f:
  w=csv.DictWriter(f,fieldnames=rs[0]);w.writeheader();w.writerows(rs)
def p95(values):
 return round(sorted(values)[math.ceil(.95*len(values))-1]/1000,2)
pairs=[];checks=[];frames={};summary=[]
paths=sorted(d.glob('*.log'))
splits={}
for first in sorted(d.glob('*.first')):
 city=first.stem
 tail=d.parent/'tail/run'/f'{city}.log'
 if not tail.exists() or (d/f'{city}.log').exists():continue
 orig=(d/f'{city}.route').read_text().splitlines()[3:]
 rest=(tail.parent/f'{city}.route').read_text().splitlines()[3:]
 n=len(orig)-len(rest)
 assert n>0 and n%2==0 and sorted(orig[n:])==sorted(rest)
 splits[first]=(0,n+2)
 splits[tail]=(n//2,None)
 paths.extend([first,tail])
for path in paths:
 city=path.stem
 if not (path.parent/f'{city}.route').exists():continue
 route=(path.parent/f'{city}.route').read_text().splitlines()[1:]
 offset,limit=splits.get(path,(0,None))
 route=route[:limit]
 legs={};ok={};times={}
 for line in path.read_text(errors='replace').splitlines():
  if limit and line.startswith(f'tour jump {limit} '):break
  a=line.split()
  if line.startswith('seven pose '):check=dict(city=city,pose=a[2].removeprefix('Freeze_Inventory_Atlas_'))
  if line.startswith('inventory diff '):check[a[2]]=int(a[3]);check[a[2]+'_over8']=int(a[4])
  if line.startswith('atlas check '):
   check.update(zip(['passes','hits','directional','errors'],map(int,a[2:])))
   checks.append(check)
  if line.startswith('tour jump '):ok[int(a[2])]=int(a[-1])
  if line.startswith('tour leg '):
   i=int(a[2])
   assert route[i].split()[0]==a[4]
   legs[i]=dict(name=a[4],start=tuple(map(int,a[5:8])),end=tuple(map(int,a[8:11])),frames=int(a[11]),fps=float(a[12]),worst=float(a[13]),swap=float(a[14]),calls=int(a[15]),sprites=int(a[16]),slow=int(a[19]))
  if line.startswith('atlas times '):times[int(a[2])]=list(map(int,a[3:]))
  if line.startswith('atlas leg '):
   i,on,bound,n,hits,direct,pk,culled=map(int,a[2:])
   assert on==int(legs[i]['name'].startswith('Opt_'))
   legs[i].update(bound=bound,passes=n,hits=hits,directional=direct,packets=pk,culled=culled)
 assert len(legs)+2==len(route) and len(legs)%2==0
 for i in range(2,len(route),2):
  b,o=sorted([i,i+1],key=lambda j:legs[j]['name'])
  x,y=legs[b],legs[o]
  assert x['name'].removeprefix('Base_')==y['name'].removeprefix('Opt_')
  for j in (b,o):
   assert len(times[j])==legs[j]['frames'] and min(times[j])>0
   assert abs(1e6/st.mean(times[j])-legs[j]['fps'])<.1
  gap=max(math.dist(x[k],y[k]) for k in ('start','end'))*.0254
  match=bool(ok[b] and ok[o] and gap<=2 and y['passes'] and y['bound'] and not x['passes'] and not x['sprites'] and not y['sprites'])
  key=(city,offset+i//2-1)
  frames[key]=times[b],times[o]
  r=dict(city=city,id=key[1],name=y['name'][4:],base=x['fps'],opt=y['fps'],delta=round(y['fps']-x['fps'],2),base95=p95(times[b]),opt95=p95(times[o]),calls0=x['calls'],calls1=y['calls'],fps_ok=int(match),gap_m=round(gap,3),jump_ok=min(ok[b],ok[o]),move_m=round(math.dist(y['start'],y['end'])*.0254,2),sprites=x['sprites']+y['sprites'],passes=y['passes'],hits=y['hits'],directional=y['directional'],slow0=x['slow'],slow1=y['slow'],worst=y['worst'],route=' '.join(route[i].split()[1:]))
  pairs.append(r)
def group(city,allrows):
 rows=[r for r in allrows if r['fps_ok']]
 if not rows:return
 a,b=([v for r in rows for v in frames[r['city'],r['id']][j]] for j in (0,1))
 def rate(v):return round(1e6/st.mean(v),2)
 def sumk(k):return sum(r[k] for r in rows)
 row=dict(city=city,total=len(allrows),matched=len(rows),base=rate(a),opt=rate(b),delta=round(rate(b)-rate(a),2),base95=p95(a),opt95=p95(b),under55_before=sum(r['base']<55 for r in rows),under55_after=sum(r['opt']<55 for r in rows),under50_after=sum(r['opt']<50 for r in rows),slow0_pct=round(100*sum(v>24000 for v in a)/len(a),2),slow1_pct=round(100*sum(v>24000 for v in b)/len(b),2),hit_pct=round(100*sumk('hits')/sumk('passes'),2),dir_pct=round(100*sumk('directional')/sumk('passes'),2),calls0=round(sumk('calls0')/len(rows),1),calls1=round(sumk('calls1')/len(rows),1),frames0=len(a),frames1=len(b))
 summary.append(row);print(*list(row.values())[:14])
for city in sorted(set(r['city'] for r in pairs)):group(city,[r for r in pairs if r['city']==city])
group('All',pairs)
save('pairs.csv',pairs);save('summary.csv',summary);save('checks.csv',checks)
print('Excluded',[(r['city'],r['id'],r['gap_m'],r['passes'],r['sprites']) for r in pairs if not r['fps_ok']][:15])
print('RGB',len(checks),[(r['city'],r['pose'],r['repeat'],r['omit'],r['restore'],r['hits']) for r in checks if r['repeat'] or r['omit'] or r['restore'] or r['errors'] or r['hits']!=2])
for r in sorted(pairs,key=lambda r:r['opt'])[:12]: print(r['city'],r['id'],r['name'],r['base'],r['opt'],r['opt95'],r['fps_ok'])
