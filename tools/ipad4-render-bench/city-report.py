import csv,math,sys,zlib,collections
from pathlib import Path
root=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).parent
names={}
for row in list(csv.reader(open('out/ipad4/inventory/emitters.csv')))[1:]:
 for v in [row[3],row[6]]:
  if v:names['%08x'%(zlib.crc32(v.lower().encode())^0xffffffff)]=v
rows=[]
for file in sorted(root.glob('*.log')):
 city=file.stem
 first={}
 for line in file.read_text(errors='replace').splitlines():
  a=line.split()
  if not a:continue
  if line.startswith('tour jump '):
   groups=collections.Counter();big=collections.Counter();jump=a[5:9]
  if a[0]=='emitter':
   key=names.get(a[2],a[2])+'/'+names.get(a[3],a[3])
   groups[key]+=int(a[4]);big[key]+=int(a[5])
  if line.startswith('tour leg '):
   _,_,i,off,name,x,y,z,X,Y,Z,n,fps,worst,swap,calls,sp,lg,peak,slow=a
   move=round(math.dist((float(x),float(z)),(float(X),float(Z))))
   trim=round((int(n)-1)*1000/max(0.01,int(n)*1000/float(fps)-float(worst)),2) if int(n)>1 else 0
   if off=='1':
    r=first[i];r.update(off=float(fps),off_trim=trim,gain=round(float(fps)-r['fps'],2),deviation=round(math.dist(list(map(float,(X,Y,Z))),[r['X'],r['Y'],r['Z']])))
    continue
   sources=' | '.join(k for k,_ in (big if sum(big.values()) else groups).most_common(3))
   first[i]=dict(city=city,id=int(i),name=name,x=int(x),y=int(y),z=int(z),X=int(X),Y=int(Y),Z=int(Z),move=move,frames=int(n),fps=float(fps),worst=float(worst),swap=float(swap),calls=int(calls),sprites=int(sp),large=int(lg),peak=int(peak),slow=int(slow),off='',gain='',deviation='',sources=sources,trim=trim,off_trim="",jump_ok=int(jump[3]))
 if first:
  rows+=list(first.values())
  print(city,len(first),min((r['fps'],r['name']) for r in first.values()),'slow',sum(r['fps']<55 for r in first.values()),'stuck',sum(r['move']<10 for r in first.values()))
if rows:
 with open(root/'summary.csv','w') as f:
  w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
