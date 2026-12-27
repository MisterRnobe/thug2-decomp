"""Route-specific diagnostic atlas. Run from game root with staging dir and level codes."""
import sys,math,io,csv,struct,re,itertools,subprocess,collections,concurrent.futures,time,traceback
from pathlib import Path
sys.path.insert(0,'tools/ipad4-render-bench')
from bake_combined import opaque_textures,plane
root=Path(sys.argv[1])
def make(city):
 t=time.monotonic()
 def status(*a):print(city,round(time.monotonic()-t,1),*a,flush=True)
 bin=root/'bin'
 source=Path('out/macos-game-data/Data/levels')/city/city
 scn=source.with_suffix('.scn.xbx')
 lines=(root/'prep'/f'{city}.log').read_text(errors='replace').splitlines()
 n=max(int(l.split()[2]) for l in lines if l.startswith('inventory list '))
 start=next(i for i,l in enumerate(lines) if l.startswith(f'inventory list {n} '))
 live=[l.split() for l in lines[start:] if l.startswith('meshinfo ')][:n]
 assert len(live)==n and all(int(a[1])==j+1 for j,a in enumerate(live))
 identities=[struct.pack('<I4f',int(a[2]),*map(float,a[3:7])) for a in live]
 counts=collections.Counter(identities)
 def run(tool,*args):return subprocess.check_output([bin/tool,scn,*args])
 scene=list(csv.DictReader(run('far-mesh').decode().splitlines()))
 solid=opaque_textures(source.with_suffix('.tex.xbx'))
 names={int.from_bytes(m[1],'little'):m[2].lower() for m in re.finditer(b'[+](....)([ -~]{1,160})\x00',source.with_suffix('.qb').read_bytes(),re.S)}
 def key(m,b):return int(m),*(round(float(x),3) for x in b)
 lookup=collections.defaultdict(list)
 for i,r in enumerate(scene):lookup[key(r['material'],[r[k] for k in ('x','y','z','radius')])].append(i)
 def tris(data):
  f=io.BytesIO(data);out=[]
  for r in scene:
   size,=struct.unpack('<I',f.read(4));out.append(f.read(36*size))
  assert not f.read()
  return out
 alltris=tris(run('export_all'));face=tris(run('export','--faces'));opaque=tris(run('export'))
 boxes=[struct.pack('<6f',1,1,1,-1,-1,-1)]*n
 depth=[struct.pack('<I6f',0xffffffff,*([0]*6))]*n
 flags=[0]*len(scene);mapping={};planes={}
 for j,a in enumerate(live):
  ids=lookup[key(a[2],a[3:7])]
  if counts[identities[j]]!=1 or len(ids)!=1 or int(a[15]) or a[3:7]!=a[7:11]:continue
  i=ids[0];r=scene[i]
  if not alltris[i]:continue
  pts=list(zip(*struct.iter_unpack('<3f',alltris[i])))
  bounds=[min(float(r[k]),min(v)) for k,v in zip(('x0','y0','z0'),pts)]+[max(float(r[k]),max(v)) for k,v in zip(('x1','y1','z1'),pts)]
  boxes[j]=struct.pack('<6f',*bounds)
  if face[i]:
   ps=[p for tri in struct.iter_unpack('<9f',face[i]) if (p:=plane(tri))]
   if ps:planes[j]=ps
  if not int(r['texture']):continue
  mapping[i]=j
  name=names.get(int(r['sector']),b'')
  block=not int(a[13]) and not int(a[14]) and int(r['texture']) in solid and b'night' not in name
  flags[i]=2 if block else 1
  big=[]
  if block:
   for tri in struct.iter_unpack('<9f',opaque[i]):
    x,y,z,a1,b,c,u,v,w=tri
    a1-=x;b-=y;c-=z;u-=x;v-=y;w-=z
    if (b*w-c*v)**2+(c*u-a1*w)**2+(a1*v-b*u)**2>3100**2:big.append(struct.pack('<9f',*tri))
  depth[j]=struct.pack('<I',len(big))+boxes[j]+b''.join(big)
 width=((n+31)//32)*4
 samples=set()
 for line in lines:
  if not line.startswith(f'tour eye ') or int(line.split()[3])!=n:continue
  x,y,z,dx,dz=map(float,line.split()[4:9])
  h=round(math.atan2(-dx,-dz)*16/math.pi)%32
  samples.add((math.floor(x*.0508),math.floor(y*.1016),math.floor(z*.0508),h))
 cells=sorted({(x//4,y//4,z//4) for x,y,z,h in samples})
 offsets=list(itertools.product(range(3),repeat=3))
 def grid(c):return [tuple(2*i+j for i,j in zip(c,o)) for o in offsets]
 points=sorted({p for c in cells for p in grid(c)})
 status('meshes',n,'mapped',len(mapping),'blocks',flags.count(2),'cells',len(cells),'samples',len(samples))
 prefix=' '.join(map(str,[len(flags),*flags]))+'\n'
 def batch(ps):
  raw=prefix+''.join(f'{x/.0254} {y/.0508} {z/.0254}\n' for x,y,z in ps)
  rows=subprocess.check_output([bin/'cube_probe',scn,'1','60'],input=raw.encode()).splitlines()
  assert len(rows)==len(ps) and all(len(r)==len(scene) for r in rows)
  return [(p,int(r[::-1],2)) for p,r in zip(ps,rows)]
 values={}
 with concurrent.futures.ThreadPoolExecutor(7) as pool:
  for b in pool.map(batch,[points[j:j+100] for j in range(0,len(points),100)]):values.update(b)
 result={};base={}
 for cell in cells:
  m=-1
  for p in grid(cell):m&=values[p]
  mask=sum(1<<j for i,j in mapping.items() if m&(1<<i))
  base[cell]=mask
  x,y,z=[(v+.5)*s/.0254 for v,s in zip(cell,[2,1,2])]
  mask|=sum(1<<j for j,ps in planes.items() if not (mask>>j)&1 and all(a*x+b*y+c*z>limit for a,b,c,limit in ps))
  result[(*cell,-1,1)]=mask
 status('cube ready')
 jobs=sorted({(x//k,y//k,z//k,h,4//k) for x,y,z,h in samples for k in [1,2,4]})
 data=bytearray(struct.pack('<II',n,len(jobs))+b''.join(depth))
 for x,y,z,h,div in jobs:
  data.extend(struct.pack('<5i',x,y,z,h,div)+base[x//div,y//div,z//div].to_bytes(width,'little'))
 masks=subprocess.check_output([bin/'heading'],input=data)
 assert len(masks)==width*len(jobs)
 for j,(x,y,z,h,div) in enumerate(jobs):
  result[x,y,z,h,div]=result[x//div,y//div,z//div,-1,1]|int.from_bytes(masks[j*width:j*width+width],'little')
 out=root/'run'/f'{city}.map'
 with out.with_suffix('.tmpmap').open('wb') as f:
  f.write(struct.pack('<4s4sII',b'TVR1',city.encode(),n,len(result)))
  f.write(b''.join(identities)+b''.join(boxes))
  for k,v in sorted(result.items()):f.write(struct.pack('<5i',*k)+v.to_bytes(width,'little'))
 out.with_suffix('.tmpmap').replace(out)
 status('done',len(result),out.stat().st_size)
for city in sys.argv[2:]:
 while not (root/'prep'/f'{city}.log').exists():time.sleep(3)
 try:make(city)
 except Exception:traceback.print_exc()
