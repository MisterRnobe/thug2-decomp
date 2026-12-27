from pathlib import Path
import statistics as st,csv,sys
d=Path(sys.argv[1])
p=d/'cars/run/LA.log'
poses=[];live=[]
for line in p.read_text(errors='replace').splitlines():
 a=line.split()
 if line.startswith('focus total '):modes={};total=int(a[2])
 if line.startswith('focus timing '):
  modes.setdefault(int(a[2]),[]).append(list(map(float,a[3:8])))
 if line.startswith('inventory done '):
  assert int(a[-1])==0 and set(modes)==set(range(4))
  row={'pose':len(poses),'reported':total}
  for k in [0,3]:
   assert len(modes[k])==2
   for name,col in zip(['ms','cpu','all','world','indices'],zip(*modes[k])):
    row[('on_' if k==0 else 'off_')+name]=round(st.mean(col),3)
  row['removed']=row['on_all']-row['off_all']
  assert row['on_world']==row['off_world']
  print(row);poses.append(row)
 if line.startswith('tour leg ') and a[4] in ['Opt_Cars_Overpass02','Opt_NoTraffic_Overpass02']:
  live.append(dict(leg=a[2],vehicles=int('NoTraffic' not in a[4]),start=' '.join(a[5:8]),end=' '.join(a[8:11]),fps=float(a[12]),draws=int(a[15]),sprites=int(a[16])))
assert len(poses)==4 and len(live)==16
for k in [1,0]:
 group=[r for r in live if r['vehicles']==k]
 print(k,[r['fps'] for r in group],st.median(r['fps'] for r in group),[r['draws'] for r in group])
print('traj',set((r['start'],r['end'],r['sprites']) for r in live))
for name,rows in [('traffic',poses),('driving',live)]:
 with (d/(name+'.csv')).open('w') as f:
  w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
