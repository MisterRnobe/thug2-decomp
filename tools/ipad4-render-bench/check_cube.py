"""Run from repo root with probe executable alongside this script."""
from pathlib import Path
import random,sys,csv, subprocess, collections, itertools, math
D=Path('out/ipad4/mesh-inventory-20261226')
if len(sys.argv)!=5:
    sys.exit('usage: check_cube.py PROBE WINDING LIMIT OUTPUT_DIR')
root=Path(sys.argv[4])
root.mkdir(parents=True,exist_ok=True)
def key(mat,values):
    return (int(mat),*(round(float(x),3) for x in values))
for city in ('NO','BE','BA','LA'):
    scene=list(csv.DictReader((D/f'{city}.csv').open()))
    lookup=collections.defaultdict(list)
    for i,r in enumerate(scene):
        lookup[key(r['material'],[r[k] for k in ('x','y','z','radius')])].append(i)
    for line in (D/f'{city}.log').read_text(errors='replace').splitlines():
        a=line.split()
        if line.startswith('seven pose'): name=city+'_'+a[2].split('Inventory_')[-1]
        if line.startswith('inventory list'):
            eye=list(map(float,a[4:7]))
            rows={};flags=[0]*len(scene);owners={}
        if line.startswith('meshinfo '):
            ids=lookup[key(a[2],a[3:7])]
            if len(ids)!=1 or int(scene[ids[0]]['texture'])==0 or int(a[15]) or a[3:7]!=a[7:11]:continue
            i=ids[0]
            rows[int(a[1])]=i
            flags[i]=2 if not int(a[13]) and not int(a[14]) else 1
        if line.startswith('owners '):
            i,draws,missing,pixels=map(int,a[1:])
            owners[i]=None if missing or not draws else pixels
        if not line.startswith('inventory done'):continue
        samples=[eye];sizes=[0,2,4,8]
        rng=random.Random(42)
        for s in sizes[1:]:
            step=[s/.0254,s/.0508,s/.0254]
            base=[math.floor(v/h)*h for v,h in zip(eye,step)]
            samples.extend([[v+t*h for v,t,h in zip(base,off,step)] for off in itertools.product((0,.5,1),repeat=3)])
            samples.extend([[v+rng.random()*h for v,h in zip(base,step)] for _ in range(16)])
        data=' '.join(map(str,[len(flags),*flags,*itertools.chain(*samples)]))
        out=subprocess.check_output([sys.argv[1],f'out/macos-game-data/Data/levels/{city}/{city}.scn.xbx',*sys.argv[2:4]],input=data,text=True).splitlines()
        assert len(out)==len(samples) and all(len(o)==len(scene) for o in out)
        print(name,len(rows),'static matches',len(owners),'queued',flush=True)
        for j,s in enumerate(sizes):
            start=1+(j-1)*43
            masks=out[start:start+27] if j else out[:1]
            checks=out[start+27:start+43] if j else []
            hidden={k for k,i in rows.items() if all(m[i]=='1' for m in masks)}
            # Save in scene file order. No queue or ownership labels used for baking.
            mask=sum(1<<i for i in set(rows[k] for k in hidden))
            (root/f'{name}-{s}.bits').write_bytes(mask.to_bytes((len(scene)+7)//8,'little'))
            cut=hidden & owners.keys()
            unstable=sum(any(m[rows[k]]!='1' for m in checks) for k in cut)
            bad={k:owners[k] for k in cut if owners[k]}
            print(s,'m',sum(owners[k]==0 for k in cut),'zero',sum(owners[k] is None for k in cut),'unknown',len(bad),'visible',sum(bad.values()),'pixels',list(bad.items())[:5],unstable,'unstable',flush=True)
