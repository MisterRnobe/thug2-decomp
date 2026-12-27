from pathlib import Path
import math,statistics,collections,csv,sys
d=Path(sys.argv[1])
rows=[];details=[]; blocks=[]
for city in ['BA','LA']:
 for folder in ['run','seven/run']:
  p=d/folder/(city+'.log')
  if not p.exists():continue
  for line in p.read_text(errors='replace').splitlines():
   a=line.split()
   if line.startswith('seven pose '):
    name=a[2].split('_')[-1]; tags={}; owners=[];times=collections.defaultdict(list);diff={};calls={}
   if line.startswith('owners axis '):axis=a[2:]
   elif line.startswith('inventory list '):eye=list(map(float,a[4:7]))
   elif line.startswith('meshinfo '):tags[int(a[1])]=a
   elif line.startswith('owners '):
    k,n,missing,px=map(int,a[1:]);m=tags[k];xyz=list(map(float,m[7:10]))
    near=(math.dist(xyz,eye)-float(m[10]))*.0254
    owners.append(dict(pose=len(rows),name=name,mesh=k,material=m[2],near=round(near,2),moving=m[15],passes=m[12],draws=n,missing=missing,pixels=px,hidden=int(n>0 and not missing and not px),x=m[7],y=m[8],z=m[9]))
   elif line.startswith('inventory diff '):diff[a[2]]=int(a[3])
   elif line.startswith('focus timing '):
    times[int(a[2])].append(list(map(float,a[3:8])))
    hits=a[8];total=a[9]
   elif line.startswith('inventory done '):
    assert a[2]=='0' and len(times)==3
    r=dict(id=len(rows),name=name,eye=' '.join(map(str,eye)),axis=' '.join(axis),meshes=len(owners),hidden=sum(x['hidden'] for x in owners),missing=sum(x['missing'] for x in owners),movers=sum(int(x['moving']) for x in owners),**diff)
    for k,label in enumerate(['full','omitZero','cut60']):
     for field,v in zip(['ms','cpu','all','world','indices'],zip(*times[k])):r[label+'_'+field]=round(statistics.mean(v),3)
    print(name,r['eye'],axis,len(owners),r['hidden'],r['missing'],r['movers'],diff,hits,total)
    print('world,ms,cpu',[(r[l+'_world'],r[l+'_ms'],r[l+'_cpu']) for l in ['full','omitZero','cut60']])
    for lo,hi in [(-9999,30),(30,60),(60,100),(100,9999)]:
     subset=[x for x in owners if lo<=x['near']<hi]
     print(hi,len(subset),sum(x['hidden'] for x in subset),sum(x['pixels'] for x in subset),end=' | ')
    print()
    rows.append(r);details+=owners
   elif line.startswith('seven block '):
    assert a[-1]=='0'
    times[int(a[3])].append(list(map(float,a[4:12])))
   elif line.startswith('seven done '):
    assert a[2]=='0' and len(times)==8
    for i,mode in enumerate('full dry small flat one empty noWorld skip'.split()):
     b=dict(pose=len(blocks)//8,name=name,mode=mode)
     for field,v in zip('ms cpu drain draws world indices vertices scaled'.split(),zip(*times[i])):b[field]=round(statistics.median(v),3)
     blocks.append(b)
    print(name,blocks[-8]['world'],[b['ms'] for b in blocks[-8:]])
for fn,tab in [('poses',rows),('meshes',details),('blocks',blocks)]:
 if tab:
  with (d/(fn+'.csv')).open('w') as f:
   w=csv.DictWriter(f,fieldnames=tab[0]);w.writeheader();w.writerows(tab)
