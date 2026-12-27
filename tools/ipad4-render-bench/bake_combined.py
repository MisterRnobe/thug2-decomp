"""Bake the diagnostic New Orleans route with an existing guarded CUB2 or regenerate it."""
import argparse, collections, csv, math, struct, subprocess, tempfile
from pathlib import Path

TOOLS=Path(__file__).resolve().parent
INV=Path('out/ipad4/mesh-inventory-20261226')
LEVEL=Path('out/macos-game-data/Data/levels/NO/NO.scn.xbx')
N=2938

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

def make_depth(out):
    inv=INV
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
    raw=(out/'NO.cube').read_bytes()
    with (out/'NO.depth').open('wb') as f:
        n=m=0
        for j in range(2938):
            mat,*b=struct.unpack_from('<I4f',raw,12+j*20)
            match=lookup[key(mat,b)]
            if len(match)!=1:continue
            i=match[0];r=scene[i]
            points=[]
            if int(r['texture']) in solid and 'night' not in names[j]:
                for v in struct.iter_unpack('<9f',tri[i]):
                    a,b,c,d,e,g,k,l,h=v
                    d-=a;e-=b;g-=c;k-=a;l-=b;h-=c
                    if (e*h-g*l)**2+(g*k-d*h)**2+(d*l-e*k)**2>3100**2:points.append(struct.pack('<9f',*v))
            bounds=[float(r[k]) for k in ('x0','y0','z0','x1','y1','z1')]
            f.write(struct.pack('<II6f',j,len(points),*bounds)+b''.join(points))
            n+=1;m+=len(points)
        print(n,m)

def plane(t):
    x,y,z,a,b,c,u,v,w=t
    a-=x;b-=y;c-=z;u-=x;v-=y;w-=z
    nx,ny,nz=b*w-c*v,c*u-a*w,a*v-b*u
    length=math.hypot(nx,ny,nz)
    if length<1.e-6:return None
    # Test the entire 2 x 1 x 2 m camera cell against the triangle plane.
    threshold=nx*x+ny*y+nz*z+(abs(nx)+.5*abs(ny)+abs(nz))/.0254+.1*length
    return nx,ny,nz,threshold

def geometry(d,raw):
    def key(m,b):return (int(m),*(round(float(x),3) for x in b))
    lookup=collections.defaultdict(list)
    with (d/'planes').open('rb') as f, (INV/'NO.csv').open() as table:
        for r in csv.DictReader(table):
            n,=struct.unpack('<I',f.read(4))
            polys=[plane(t) for t in struct.iter_unpack('<9f',f.read(36*n))]
            lookup[key(r['material'],[r[k] for k in ('x','y','z','radius')])].append([p for p in polys if p])
        assert not f.read()
    ids=[raw[12+i*20:32+i*20] for i in range(N)]
    counts=collections.Counter(ids)
    faces={}
    for i,identity in enumerate(ids):
        mat,*bounds=struct.unpack('<I4f',identity)
        candidates=lookup[key(mat,bounds)]
        if counts[identity]==1 and len(candidates)==1 and candidates[0]:
            faces[i]=candidates[0]
    return faces

def fingerprint(raw):
    h=2166136261
    for b in raw:h=((h^b)*16777619)&0xffffffff
    return h

def pack(d):
    raw=(d/'NO.cube').read_bytes()
    magic,n,rows=struct.unpack_from('<4sII',raw)
    assert magic==b'CUB2' and n==N and len(raw)==12+20*N+380*rows
    faces=geometry(d,raw)
    grids={}
    for div in (1,2,4):
        data=(d/f'grid{div}').read_bytes()
        fmt,count,bins,size=struct.unpack_from('<4sIII',data)
        assert fmt==f'YAW{div}'.encode() and count==rows and bins==32 and len(data)==16+size*376
        grids[div]={(r,h):int.from_bytes(bits,'little') for r,h,bits in struct.iter_unpack('<ii368s',data[16:])}
    pool={};refs=[];directory=[];usage=collections.Counter()
    def add(key,div,values):
        directory.append((key,len(refs),div))
        for v in values:refs.append(pool.setdefault(v,len(pool)))
    for row in sorted({i for i,h in grids[1]}):
        pos=12+20*N+row*380
        a,b,c=struct.unpack_from('<3i',raw,pos)
        x,y,z=(2*a+1)/.0254,(b+.5)/.0254,(2*c+1)/.0254
        base=int.from_bytes(raw[pos+12:pos+380],'little')
        face=0
        for j,ps in faces.items():
            if not (base>>j)&1 and all(nx*x+ny*y+nz*z>limit for nx,ny,nz,limit in ps):
                face|=1<<j
        # The 33rd entry is a heading-independent fallback.
        for h in range(32):
            if (row,h) not in grids[1]:continue
            div=1;chosen=[face|grids[1][row,h]]
            score=chosen[0].bit_count()
            for scale,minimum in ((2,8),(4,16)):
                masks=[face|grids[scale][row*scale**3+k,h] for k in range(scale**3)]
                mean=sum(b.bit_count() for b in masks)/len(masks)
                if mean>=score+minimum:div,chosen,score=scale,masks,mean
            usage[div]+=1
            add(row*33+h,div,chosen)
        add(row*33+32,1,[face])
    if len(pool)>65535:raise ValueError('mask pool exceeds 16-bit indices')
    with (d/'NO.yaw').open('wb') as f:
        f.write(struct.pack('<4s5I',b'COM1',rows,fingerprint(raw),len(directory),len(refs),len(pool)))
        for item in directory:f.write(struct.pack('<III',*item))
        f.write(struct.pack(f'<{len(refs)}H',*refs))
        for mask in pool:f.write(mask.to_bytes(368,'little'))
    print('one-sided meshes',len(faces),'divisions',dict(usage),'refs',len(refs),'unique',len(pool),'bytes',(d/'NO.yaw').stat().st_size)

def build(d):
    def compile(src,name,scene=False):
        extra=['src/base/core/checked_index.cpp'] if scene else []
        subprocess.run(['clang++','-O3','-std=c++20','-Isrc','-Iout/deps/gsl/include',TOOLS/src,*extra,'-o',d/name],check=True)
    if not (d/'NO.cube').exists():
        compile('cube_probe.cpp','probe',True)
        subprocess.run(['python3',TOOLS/'bake_no.py',d,'2','--route'],check=True)
    compile('hiz/export.cpp','export',True)
    with (d/'planes').open('wb') as f:subprocess.run([d/'export',LEVEL,'--faces'],stdout=f,check=True)
    with (d/'tris').open('wb') as f:subprocess.run([d/'export',LEVEL],stdout=f,check=True)
    make_depth(d)
    compile('bake_directions.cpp','bake')
    for div in (1,2,4):
        subprocess.run([d/'bake',d,str(div)],check=True)
        (d/'NO.yaw').replace(d/f'grid{div}')
    pack(d)

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('folder',type=Path)
    parser.add_argument('--pack-only',action='store_true')
    args=parser.parse_args()
    if args.pack_only:pack(args.folder)
    else:
        with tempfile.TemporaryDirectory() as temp:
            d=Path(temp)
            for name in ('NO.cube','city.route'):
                p=args.folder/name
                if p.exists(): (d/name).write_bytes(p.read_bytes())
            build(d)
            for name in ('NO.cube','NO.yaw'):
                (args.folder/name).write_bytes((d/name).read_bytes())
