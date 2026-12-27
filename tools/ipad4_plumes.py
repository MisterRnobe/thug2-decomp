"""Static NewFlat eligibility and looping sprite composites for iPad."""
import csv
import math
import zlib
from pathlib import Path

# Order follows the 11 original rows of the effect atlas.
SOURCES = {
    'apm_spray_01': 'mist', 'dt_generic_particle01': 'smoke',
    'dt_nj_puff01b': 'dust', 'dt_flametest01': 'fire',
    'hi_cp_smoke': 'smoke', 'ba_apm_smokepuff01s': 'smoke',
    'apm_flame_01': 'fire', 'apm_flamequad_01': 'fire',
    'ru_tb_puff_01': 'smoke', 'jow_no_puff01': 'dust',
    'dt_nj_puff02': 'dust', 'dt_nj_waterdrop05': 'spray',
    'apm_fallingwater_01': 'spray', 'apm_water_splash01': 'spray',
    'water_spray': 'spray', 'dt_nj_waterdrop04': 'mist',
}
SPEED = dict(smoke=9, mist=12, dust=16, fire=24, spray=24)


def checksum(name):
    return zlib.crc32(name.lower().encode()) ^ 0xffffffff


def classify(row):
    texture = row['texture'].lower()
    name = row['name'].lower().removesuffix('_fast_particle_params')
    if row['type'].lower() != 'newflat':
        return 'scripted motion or trail'
    if not name or not texture:
        return 'missing label or texture'
    if texture not in SOURCES:
        return 'individual shapes or trajectories'
    if row['blendmode'].lower() not in ('add','blend'):
        return 'custom blend'
    if float(row['emitrate'] or 0)*float(row['lifetime'] or 0) < 16:
        return 'sparse or unknown emission'
    # Loose objects, impacts and gameplay cues can share a cloud material.
    if any(word in name for word in ('debris','blood','headdecap','headspit','portalwind',
            'embers_start','phoenix','hoagie','suitcase','jow_sc_books','jow_ph_trash',
            'jow_dj_crates','jow_dj_damfoam','jow_dj_valvespurt','jow_dj_damspurt')):
        return 'distinct objects or dedicated water'
    if texture == 'water_spray' and 'sprinkler' not in name:
        return 'wide field'
    if texture == 'dt_flametest01' and not any(w in name for w in ('fire','torch')):
        return 'directional embers'
    if texture == 'apm_spray_01' and 'particlebox_' in name and float(row['startradius'] or 0)<10:
        return 'shared ambient preset'
    if (name.startswith('ba_se_particle_spout') and texture=='dt_nj_waterdrop05') or (
            name.startswith('water_sprinkler') and texture=='water_spray'):
        return 'jet'
    return 'plume'


def entries(path):
    with Path(path).open() as f:
        for record in csv.DictReader(f):
            label = record['name'].lower().removesuffix('_fast_particle_params')
            yield record, (checksum(label),checksum(record['texture'])), classify(record)


def rules(path):
    # A name reused on another map must be safe for every matching material.
    allowed, denied = {}, set()
    for r,key,reason in entries(path):
        if reason in ('plume','jet'):
            value=(r['texture'].lower(),reason=='jet')
            if key in allowed and allowed[key]!=value:
                denied.add(key)
            allowed[key]=value
        elif r['type'].lower() == 'newflat':
            denied.add(key)
    return {k:v for k,v in allowed.items() if k not in denied}


def tile(sprite, kind, frame):
    """Composite small moving puffs, fading each at the wrap point."""
    water = kind == 'spray'
    pixels = bytearray()
    h,w = len(sprite),len(sprite[0])
    centres = []
    for i in range(12 if water else 8):
        t = ((frame%16)/16 + i*.381966) % 1
        radius = (3.4 if water else 8.5) * (.85+.3*t)
        x = 16 + (10 if water else 6)*math.sin(13*i+1.6*t)
        y = 16 + (t-.5)*(22 if water else -13) + 2*math.cos(7*i)
        centres.append((x,y,radius,math.sin(math.pi*t)**2))
    for j in range(32):
        for i in range(32):
            r=g=b=a=0.
            for x,y,radius,opacity in centres:
                u,v = .5+(i+.5-x)/(2*radius), .5+(j+.5-y)/(2*radius)
                if 0<=u<1 and 0<=v<1:
                    sr,sg,sb,sa=sprite[int(v*h)][int(u*w)]
                    weight=sa*opacity
                    keep=1-weight/255
                    r,g,b,a=sr*weight+r*keep,sg*weight+g*keep,sb*weight+b*keep,weight+a*keep
            edge=min(1,i/2,j/2,(31-i)/2,(31-j)/2)
            pixels.extend((round(r/a),round(g/a),round(b/a),round(a*edge)) if a and edge else (0,0,0,0))
    return pixels


def audit(inventory, atlas, out):
    """Report one decision per QB entry, checking the actual compiled rule table."""
    from collections import Counter
    import re
    import subprocess
    import tempfile
    rows=list(entries(inventory))
    root=Path(__file__).resolve().parents[1]
    expected=rules(inventory)
    keys=set()
    with atlas.open() as f:
        for line in f:
            match=re.match(r'    \{0x([0-9a-f]{8})u, \{0x([0-9a-f]{8})u,(\d+),(\d+)\}, (\d+), ([01])\},',line)
            if match:
                key=tuple(int(s,16) for s in match.groups()[:2])
                if key in keys or key not in expected or bool(int(match[6]))!=expected[key][1] or int(match[3])!=11+list(SOURCES).index(expected[key][0]):
                    raise ValueError(f'Unexpected baked rule {key}')
                keys.add(key)
    if keys!=set(expected):
        raise ValueError(f'Missing baked rules: {set(expected)-keys}')
    query=''.join(f"{k[0]} {k[1]} {r['startradius'] or 0} {r['local_space']}\n" for r,k,_ in rows)
    with tempfile.TemporaryDirectory() as tmp:
        exe=Path(tmp)/'audit'
        subprocess.run(['c++','-std=c++20','-I',root/'src',root/'tools/tests/ipad4-plume-audit.cpp','-o',exe],check=True)
        existing=subprocess.check_output([exe],input=query,text=True).splitlines()
    counts=Counter()
    with out.open('w',newline='') as f:
        writer=csv.DictWriter(f, fieldnames=[*rows[0][0],'path','reason'])
        writer.writeheader()
        for (r,key,reason),old in zip(rows,existing,strict=True):
            if r['type'].lower()!='newflat':
                path='flexible'
            elif old in ('cluster','ribbon'):
                path,reason='special',old
            elif old=='drops':
                path,reason='sprites','thinned drops'
            elif key in keys:
                path,reason='animated','jet' if expected[key][1] else SOURCES[expected[key][0]]
            else:
                path='sprites'
                if reason=='plume':
                    reason='ambiguous label'
            counts[path]+=1
            writer.writerow(dict(r,path=path,reason=reason))
    print(len(rows),'definitions,',len(keys),'baked pairs,',dict(counts))


if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--inventory',type=Path,default=Path('out/build/ipad4/plumes/emitters.csv'))
    parser.add_argument('--atlas',type=Path,default=Path('out/build/ipad4/effect_atlas.inc'))
    parser.add_argument('--out',type=Path,default=Path('out/ipad4/plume-coverage.csv'))
    args=parser.parse_args()
    audit(args.inventory,args.atlas,args.out)
