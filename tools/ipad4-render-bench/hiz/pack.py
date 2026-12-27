"""Pack only geometry, camera and labelled candidates for standalone replay."""
import csv,math,sys,struct,collections
from pathlib import Path
out=Path(sys.argv[1])
base=Path('out/ipad4/cube-probe/NO/guarded')
inv=Path('out/ipad4/mesh-inventory-20261226')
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
solid=opaque_textures(Path('out/macos-game-data/Data/levels/NO/NO.tex.xbx'))
names={int(r['id'])-1:r['object'].lower() for r in csv.DictReader(open(inv/'meshes.csv')) if r['scene'].startswith('NO_')}
scene=list(csv.DictReader(open(inv/'NO.csv')))
def key(m,x):return (int(m),*(round(float(a),3) for a in x))
lookup=collections.defaultdict(list)
tri=[]
with (out/'tris').open('rb') as f:
    for i,r in enumerate(scene):
        lookup[key(r['material'],[r[k] for k in ('x','y','z','radius')])].append(i)
        count=struct.unpack('<I',f.read(4))[0]
        tri.append(f.read(count*36))
    assert not f.read()
for folder in ('v2','vcheck'):
    raw=(base/folder/'NO.cube').read_bytes()
    assert raw[:4]==b'CUB2'
    ids=[raw[12+i*20:32+i*20] for i in range(2938)]
    counts=collections.Counter(ids)
    idx={v:i for i,v in enumerate(ids) if counts[v]==1}
    masks={struct.unpack_from('<3i',raw,i):int.from_bytes(raw[i+12:i+380],'little') for i in range(12+2938*20,len(raw),380)}
    for l in (base/folder/'run.log').read_text().splitlines():
        a=l.split()
        if l.startswith('seven pose'):
            name=a[2].split('Inventory_TRG_')[1];rider=list(map(float,a[3:]))
        if l.startswith('inventory list'):
            eye=list(map(float,a[4:]));mask=masks[tuple(math.floor(k*.0254/v) for k,v in zip(eye,(2,1,2)))]
            meshes={};owners=[]
        if l.startswith('meshinfo '):
            j=idx.get(struct.pack('<I4f',int(a[2]),*map(float,a[3:7])))
            matches=lookup[key(a[2],a[3:7])]
            if j is None or a[15]!='0' or a[3:7]!=a[7:11] or len(matches)!=1:continue
            i=matches[0];r=scene[i]
            block=int(r['texture']) in solid and 'night' not in names[j] and int(a[13])==int(a[14])==0
            bounds=[float(r[k]) for k in ('x0','y0','z0','x1','y1','z1')]
            meshes[int(a[1])]=(bounds,tri[i] if block else b'',(mask>>j)&1)
        if l.startswith('owners '):
            k,n,missing,px=map(int,a[1:])
            if k in meshes:owners.append((k,px if n and not missing else -1))
        if l.startswith('inventory done'):
            with (out/(name+'.bin')).open('wb') as f:
                f.write(struct.pack('<6fI',*eye,*rider,len(owners)))
                for k,px in owners:
                    bounds,t,skip=meshes[k]
                    f.write(struct.pack('<6fiIII',*bounds,px,k,skip,len(t)//36))
                    f.write(t)
            print(name,len(owners),sum(not meshes[k][2] for k,px in owners))
