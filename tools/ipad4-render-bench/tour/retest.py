from pathlib import Path
import sys,csv,shutil
root=Path(sys.argv[1])
d=root/'retest/run'
d.mkdir(exist_ok=True,parents=True)
rows=list(csv.DictReader((root/'run/pairs.csv').open()))
checks=list(csv.DictReader((root/'run/checks.csv').open()))
selected=[]
for c in sorted({r['city'] for r in rows}):
 picks=[r for r in rows if r['city']==c and (float(r['opt'])<55 or float(r['delta'])>20 or float(r['delta']) < -3 or r['fps_ok']=='0' or any(a['city']==c and a['pose']==r['name'] and (int(a['omit']) or int(a['hits'])!=2) for a in checks))]
 picks.sort(key=lambda r:(not any(a['city']==c and a['pose']==r['name'] and (int(a['omit']) or int(a['hits'])!=2) for a in checks),float(r['opt'])))
 if not picks:continue
 selected.append(c)
 if (d/f'{c}.log').exists():continue
 legs=[r['name']+' '+r['route'] for r in picks]
 route=[c]+['Freeze_Inventory_Atlas_'+legs[i%len(legs)] for i in range(2)]
 for i in range(4):
  for j,l in enumerate(legs):
   route+=[prefix+l for prefix in (['Opt_','Base_'] if (i+j)%2 else ['Base_','Opt_'])]
 (d/f'{c}.route').write_text('\n'.join(route)+'\n')
 shutil.copyfile(root/'run'/f'{c}.map',d/f'{c}.map')
print(' '.join(selected))
