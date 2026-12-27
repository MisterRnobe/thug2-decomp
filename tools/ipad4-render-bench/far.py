import math, re, struct, zlib, csv, sys
from pathlib import Path
from collections import Counter
data=Path('out/macos-game-data/Data/levels/BO')
names={}
for qb in data.glob('*.qb'):
    buf=qb.read_bytes()
    for m in re.finditer(rb'\x2b(.{4})([ -~]{1,180})\0',buf,re.S):
        key=struct.unpack('<I',m[1])[0]
        if (zlib.crc32(m[2].lower().replace(b'/',b'\\'))^0xffffffff)==key:
            names[key]=m[2].decode()
rows=list(csv.DictReader(open(sys.argv[1])))
for r in rows:r['name']=names.get(int(r['sector']),'')
rules=[
 ('lighting',r'light|flare|glo|lamp|shad|grime|reflect|neon'),
 ('green_water',r'flower|(?<!s)tree|grass|plant|leaf|bush|water|fountain|spray|spark|hedge'),
 ('rails',r'barrier|rail|fence|girder|pipe|gate|scaff|wire|grate|ladder|ramp|qp|plank|pillar|crane'),
 ('roads',r'street|ground|road|sidewalk|curb|pavement|bridge|parkfloor|concrete|stair|walkway|bostoncommon|floor|asphalt|plaza|cobble|_ledge'),
 ('buildings',r'build|office|library|church|wall|roof|house|window|ceiling|door|bank|interior|ymca|subway|loft|tower|hotel|hospital|far_view|hall|store|facade|apart|brick|awning|stadium|statehouse|_sh_|skyscraper|skyline|cheers|govtcenter|periph|entrance|sides|leftside|rightside|sub_side|room|column|chimney'),
 ('props',r'bench|trash|sign|flag|banner|barrel|cone|post|hydrant|billboard|box|car|boat|bus|statue|atm|vent|bucket|table|book|shovel|pole|can_|poster|clock|chair|board|truck|ball|train|cart|phone|crate|soda|cooler|cannon|cover|trolley|furnit|poster|ladder|mail|taxi|arcade|dumpster|booth|pedestal|portapotty'),
 ('other',r'.')]
for r in rows:
    r['group']=next(g for g,p in rules if re.search(p,r['name'],re.I))
    if r['group']=='buildings':
        r['group']=next(g for g,p in [('office','office'),('library','library|_lb_'),('church','church'),('statehouse','statehouse|_sh_'),('other_buildings','.')] if re.search(p,r['name'],re.I))
if len(rows)!=3973 or any(not r['name'] for r in rows):
    raise ValueError('Expected complete Boston scene and sector names')
with open(sys.argv[2],'wb') as out, open(sys.argv[3],'w',newline='') as report:
    table=csv.DictWriter(report,['index',*rows[0]])
    table.writeheader()
    for i,r in enumerate(rows):
        table.writerow(dict(index=i,**r))
        group=['full','lighting','green_water','rails','roads','buildings','props','other','unmapped','all_far','range60','office','library','church','statehouse','other_buildings'].index(r['group'])
        out.write(struct.pack('<4fII',*(float(r[k]) for k in ('x','y','z','radius')),int(r['material']),group))
        if sys.argv[4:] in (['H'],['I']):
            bounds=[float(r[k]) for k in ('x0','y0','z0','x1','y1','z1')]
            if not all(map(math.isfinite,bounds)) or any(bounds[k]>bounds[k+3] for k in range(3)):
                raise ValueError(r['name'])
            out.write(struct.pack('<I6f',int(r['sector']),*bounds))
print('Boston object groups:',Counter(r['group'] for r in rows))
