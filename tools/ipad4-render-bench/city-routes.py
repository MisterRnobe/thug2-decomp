from pathlib import Path
import runpy,struct,math,re,argparse

parser=argparse.ArgumentParser(description="Build iPad city.route files from playable levels")
parser.add_argument("--out",type=Path,default=Path("out/ipad4/city-routes"))
outdir=parser.parse_args().out
outdir.mkdir(parents=True,exist_ok=True)
tokens=runpy.run_path('tools/ipad4-particle-inventory.py')['tokens']
def nodes(city):
 root=Path('out/macos-game-data/Data/levels')/city
 data=(root/(city+'.qb')).read_bytes()
 names={};ts=list(tokens(data,names))
 stack=[]
 for i,(op,k,s) in enumerate(ts):
  if op==3:stack.append({})
  elif op==4:
   d=stack.pop()
   if 'pos' in d and 'class' in d:yield d
  elif stack and op==22 and ts[i+1][0]==7:
   typ,v,off=ts[i+2]
   key=names.get(k,'').lower()
   if typ==22:stack[-1][key]=names.get(v,'%08x'%v)
   if typ==30:stack[-1][key]=tuple(round(x) for x in struct.unpack_from('<fff',data,off+1))
cities='BA BO BE DJ AU NO TR LA SE SE2 SC ST PH CA AP'.split()
# Hand-checked starts from the older fixed-camera tests.
manual={'BA': [('Guell', (1992, 12, -1711), 0),
        ('Bull', (4299, 0, -1200), -90),
        ('Hospital', (245, 0, -959), 3),
        ('Spiral', (807, 0, 166), 13),
        ('Sants', (1821, 0, 2789), 90),
        ('Bridge', (3636, 0, 2862), 26),
        ('Waterfront', (6496, 0, 9167), 22),
        ('Return', (6395, 0, 8824), -154),
        ('Harbor', (3551, 0, 2433), -95),
        ('West', (444, 0, 1038), 92),
        ('East', (3941, 0, 2153), -167),
        ('Center', (2690, 0, -603), -9),
        ('Park', (1227, 120, -2558), 16),
        ('Plaza', (3053, 0, 1899), -165),
        ('Street', (3423, 0, -1204), -90)],
 'BE': [('Checkpoint', (27, 125, -1806), -75),
        ('Tunnel', (2710, 60, 1043), -90),
        ('Victory', (-2061, 120, -2198), 5),
        ('Alley', (1639, 120, -2094), 0),
        ('Zoo', (-3628, 132, -315), 0),
        ('Patio', (-1920, 125, -600), 90),
        ('HighScore', (-893, -115, -1164), -90),
        ('Roof', (-3020, 832, 3240), 23),
        ('Phil', (-3328, 160, 2400), 0),
        ('Blue', (-3036, 125, 2074), 90),
        ('Red', (2442, 65, -1768), -23),
        ('Yellow', (-3660, 125, -1805), 45),
        ('Green', (1466, 65, 2102), 0),
        ('Team', (-926, 802, 175), -90),
        ('Tagger', (1174, 95, 2537), 90)],
 'BO': [('Hospital', (2099, 14, 752), -90),
        ('BigDig', (1884, 1125, 2761), -90),
        ('Street', (-2697, 124, -1306), 90),
        ('Switch', (1227, 11, 1530), 0),
        ('Square', (78, 11, 136), 90),
        ('StateHouse', (194, 407, -2670), 0),
        ('GovCenter', (3905, 650, -923), -21),
        ('Subway', (68, -3273, 54), 0),
        ('Gurney', (3209, 47, 587), -90),
        ('Jeers', (-1815, 35, -1530), 90),
        ('Harbor', (346, 11, 2941), 0),
        ('Segway', (-1088, 131, -1479), 0),
        ('BeatBox', (-891, 131, -1008), 90),
        ('Fire', (-1802, 3, 1118), 0),
        ('Finest', (2475, 131, -2122), -44)],
 'SE': [('Pit', (-181, -2157, 8580), 0), ('Altar', (-181, -2157, 7686), 180)]}
for city in cities:
 ns=list(nodes(city))
 legs=manual.get(city,[])[:]
 def dist(p):return min((math.dist(p,q) for _,q,_ in legs),default=1e8)
 effects=[d for d in ns if d['class']=='ParticleObject']
 for d in ns:
  if d['class']=='Restart' and dist(d['pos'])>415:legs.append((d['name'],d['pos'],None))
 # Approach an emitter from the side facing the nearest playable start.
 for d in effects:
  x,y,z=d['pos']
  if dist((x,y,z))<900:continue
  a,b,c=min((q for _,q,_ in legs),key=lambda q:math.dist(q,(x,y,z)))
  angle=math.atan2(x-a,z-c)
  legs.append((d['name'],(round(x-280*math.sin(angle)),y+40,round(z-280*math.cos(angle))),round(math.degrees(angle))))
 # Fill holes on maps with few restart nodes using pedestrian paths.
 paths=[d for d in ns if d['class'].lower() in ('waypoint','pedestrian') and d.get('name')]
 while paths and len(legs)<13:
  d=max(paths,key=lambda d:dist(d['pos']))
  if dist(d['pos'])<650:break
  legs.append((d['name'],d['pos'],None))
 ordered=[legs.pop(0)]
 while legs:
  q=min(legs,key=lambda l:math.dist(ordered[-1][1],l[1]))
  ordered.append(q);legs.remove(q)
 out=[]
 for i,(name,p,heading) in enumerate(ordered):
  if heading is None:
   near=[d['pos'] for d in effects if 100<math.dist(p,d['pos'])<1400]
   target=min(near,key=lambda q:math.dist(p,q)) if near else ordered[(i+1)%len(ordered)][1]
   heading=round(math.degrees(math.atan2(target[0]-p[0],target[2]-p[2])))
  out.append(' '.join(map(str,[re.sub(r'[^a-zA-Z0-9_]','_',name),*p,heading])))
 print(city,len(out))
 (outdir/(city+'.route')).write_text(city+'\n'+'\n'.join(out)+'\n')
