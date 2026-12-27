"""Diagnostic NO visibility atlas using collision surfaces and recorded scene identities."""
import csv,math,struct,itertools,subprocess,sys,collections,concurrent.futures
from pathlib import Path
out=Path(sys.argv[1])
level=Path('out/macos-game-data/Data/levels/NO/NO')
inv=Path('out/ipad4/mesh-inventory-20261226')
data=level.with_suffix('.col.xbx').read_bytes()
def get(fmt,o):return struct.unpack_from('<'+fmt,data,o)
version,n,vc,_,_,nf,np,_=get('8I',0)
assert version==10
vbase=32+n*64
fbase=(vbase+12*nf+6*np+vc+3)&~3
cells=set()
size=int(sys.argv[2]) if len(sys.argv)>2 and sys.argv[2] in ('2','4') else 4
step=(size/.0254,size/.0508,size/.0254)
def cell(p):return tuple(math.floor(a/b) for a,b in zip(p,step))
for j in range(n):
    o=32+j*64
    nv,nt,small,packed,fo=get('HHBBI',o+6)
    vo=vbase+get('I',o+48)[0]
    low=get('fff',o+16)
    verts=[tuple(a+b/16 for a,b in zip(low,get('3H',vo+6*k))) if packed else get('3f',vo+12*k) for k in range(nv)]
    for k in range(nt):
        f=fbase+fo+k*(8 if small else 10)
        if get('H',f)[0]&0x16:continue
        a,b,c=[verts[i] for i in get('3B' if small else '3H',f+4)]
        u,v,w=[b[i]-a[i] for i in range(3)]
        r,s,t=[c[i]-a[i] for i in range(3)]
        det=u*t-r*w
        if abs(det)<1:continue
        x,y,z=zip(a,b,c)
        for i in range(math.floor(min(x)/step[0]),math.floor(max(x)/step[0])+1):
            for l in range(math.floor(min(z)/step[2]),math.floor(max(z)/step[2])+1):
                X=(i+.5)*step[0]-a[0];Z=(l+.5)*step[2]-a[2]
                h=(X*t-r*Z)/det;g=(u*Z-w*X)/det
                heights=[a[1]+h*v+g*s] if h>=0 and g>=0 and h+g<=1 else []
                heights.extend(p[1] for p in (a,b,c) if cell(p)[::2]==(i,l))
                for height in heights:
                    for offset in (45,115,185):
                        cells.add((i,math.floor((height+offset)/step[1]),l))
if '--route' in sys.argv:
    cells.clear()
    # Include the observed camera neighbourhood. Never use pixel ownership here.
    for l in Path('out/ipad4/cube-probe/NO/run.log').read_text().splitlines():
        if l.startswith('inventory list'):
            cells.add(cell(map(float,l.split()[4:7])))
for line in Path('out/ipad4/city-survey-20261226/NO.route').read_text().splitlines()[1:]:
    x,y,z,r=map(float,line.split()[1:]);r=math.radians(r)
    for k in range(-400,401,40):
        for h in (45,85,125,165,205):
            for lateral in (-50,0,50):
                cells.add(cell((x+k*math.sin(r)+lateral*math.cos(r),y+h,z+k*math.cos(r)-lateral*math.sin(r))))
def key(m,x):return (int(m),*(round(float(a),3) for a in x))
scene=list(csv.DictReader((inv/'NO.csv').open()))
lookup=collections.defaultdict(list)
for i,r in enumerate(scene):lookup[key(r['material'],[r[k] for k in ('x','y','z','radius')])].append(i)
flags=[0]*len(scene);mapping={};identity=bytearray()
for line in (inv/'NO.log').read_text().splitlines():
    if not line.startswith('meshinfo '):continue
    a=line.split()
    identity.extend(struct.pack('<I4f',int(a[2]),*map(float,a[3:7])))
    ids=lookup[key(a[2],a[3:7])]
    if len(ids)!=1 or int(scene[ids[0]]['texture'])==0 or int(a[15]) or a[3:7]!=a[7:11]:continue
    i=ids[0];mapping[i]=int(a[1])-1
    flags[i]=2 if not int(a[13]) and not int(a[14]) else 1
assert len(identity)==2938*20
def opaque_textures(path):
    # Only use known DXT1 blocks with no transparent texel in any mip.
    data=path.read_bytes()
    pos=8
    solid=set()
    for _ in range(struct.unpack_from('<I',data,4)[0]):
        k,w,h,levels,_,_,fmt,pal=struct.unpack_from('<8I',data,pos)
        pos+=32+pal
        ok=fmt in (1,2) and levels>0
        for _ in range(levels):
            size=struct.unpack_from('<I',data,pos)[0]
            pos+=4
            if ok:
                for a,b,sel in struct.iter_unpack('<HHI',memoryview(data)[pos:pos+size]):
                    if a<=b and sel&(sel>>1)&0x55555555:
                        ok=False
                        break
            pos+=size
        if ok:solid.add(k)
    return solid

names={int(r['id'])-1:r['object'].lower() for r in csv.DictReader(open(inv/'meshes.csv')) if r['scene'].startswith('NO_')}
solid=opaque_textures(level.with_suffix('.tex.xbx'))
for i,k in mapping.items():
    if flags[i]==2 and (int(scene[i]['texture']) not in solid or 'night' in names[k]):
        flags[i]=1
offsets=list(itertools.product(range(3),repeat=3))
def grid(c):return [tuple(2*i+j for i,j in zip(c,o)) for o in offsets]
points=sorted({p for c in cells for p in grid(c)})
print(len(cells),'cells',len(points),'samples',flush=True)
if '--check' in sys.argv or 'check' in sys.argv:sys.exit()
prefix=' '.join(map(str,[len(flags),*flags]))+'\n'
def batch(ps):
    raw=prefix+''.join(' '.join(str(i*h/2) for i,h in zip(p,step))+'\n' for p in ps)
    rows=subprocess.check_output([out/'probe',level.with_suffix('.scn.xbx'),'1','60'],input=raw.encode()).splitlines()
    assert len(rows)==len(ps) and all(len(r)==len(scene) for r in rows)
    return [(p,int(r[::-1],2)) for p,r in zip(ps,rows)]
values={}
with concurrent.futures.ThreadPoolExecutor(7) as pool:
    for i,b in enumerate(pool.map(batch,[points[j:j+100] for j in range(0,len(points),100)])):
        values.update(b)
        if i%50==0:print(len(values),flush=True)
with (out/'NO.cube').open('wb') as f:
    f.write(struct.pack('<4sII',b'CUB1' if size==4 else b'CUB2',2938,len(cells))+identity)
    for c in sorted(cells):
        mask=-1
        for p in grid(c):mask&=values[p]
        src=mask.to_bytes((len(scene)+7)//8,'little')
        bits=bytearray(368)
        for i,k in mapping.items():
            if src[i//8]&(1<<(i%8)):bits[k//8]|=1<<(k%8)
        f.write(struct.pack('<3i',*c)+bits)
