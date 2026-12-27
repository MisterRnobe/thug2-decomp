import collections,csv,struct,sys
from pathlib import Path
src=Path(sys.argv[1])
groups=[];allkeys=set();totals=[]
for line in src.read_text(errors='replace').splitlines():
 if line.startswith('focus scene '):
  world,late,size,mat,n,sh,q,flags=map(int,line.split()[2:])
  k=(world,late,size,mat)
  group[k]+=n
  allkeys.add(k)
  shadows+=sh
 if line.startswith('seven pose '):group=collections.Counter();shadows=0
 if line.startswith('focus total '):
  groups.append(group)
  totals.append(int(line.split()[2]))
  print('total',totals[-1],'scenes',sum(group.values()),'shadows',shadows,'other',totals[-1]-sum(group.values())-shadows)
files=collections.defaultdict(list)
base=Path('out/macos-game-data/Data/models')
for p in base.rglob('*.xbx'):
 if not p.name.lower().endswith(('.mdl.xbx','.skin.xbx')):continue
 b=p.read_bytes()
 for mat in {k[3] for k in allkeys if k[3]}:
  if struct.pack('<I',mat) in b:files[mat].append(str(p.relative_to(base)))
with src.with_name('models.csv').open('w') as f:
 w=csv.writer(f)
 w.writerow(['world','late','size','material',*range(len(groups)),'matches'])
 for k in sorted(allkeys,key=lambda k:-max(g[k] for g in groups)):
  values=[g[k] for g in groups]
  w.writerow([*k,*values,'|'.join(files[k[3]])])
  if max(values)>6 or max(values)-min(values)>2:print(k,values,files[k[3]][:2])
