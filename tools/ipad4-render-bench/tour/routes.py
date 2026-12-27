from pathlib import Path
import sys
d=Path(sys.argv[1])
for p in (d/'prep').glob('*.log'):
 city=p.stem
 if (d/'run'/f'{city}.route').exists():continue
 legs=(d/'prep'/f'{city}.route').read_text().splitlines()[1:]
 legs=[s.removeprefix('Trace_') for s in legs]
 runs=[l.split() for l in p.read_text(errors='replace').splitlines() if l.startswith('tour leg ')]
 assert len(runs)==len(legs)
 worst=sorted(range(len(legs)),key=lambda i:float(runs[i][12]))[:2]
 route=[city]+['Freeze_Inventory_Atlas_'+legs[i] for i in worst]
 for i,l in enumerate(legs):
  route+=[prefix+l for prefix in (['Opt_','Base_'] if i%2 else ['Base_','Opt_'])]
 (d/'run'/f'{city}.route').write_text('\n'.join(route)+'\n')
 print(city,len(legs),[legs[i].split()[0] for i in worst])
