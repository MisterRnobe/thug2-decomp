"""Boston continuous walk profiling. python3 tools/ipad4-walk-profile.py GROUPS.csv OUTPUT_DIR RUN.log ..."""
from collections import defaultdict
import csv,math,json,sys
from pathlib import Path
from statistics import mean
fields='lap tick goal x y z cx cy cz pre draw swap select opaque late issued sprites visible lateVisible replaced changes bytes'.split()
out=Path(sys.argv[2])
out.mkdir(exist_ok=True,parents=True)
groups=list(csv.DictReader(open(sys.argv[1])))
assert all(int(r["index"])==i for i,r in enumerate(groups))
spheres=[tuple(float(r[k])*.0254 for k in ('x','y','z','radius')) for r in groups]
def write(name,rows):
    with (out/name).open('w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
def read(log,run):
    laps={}
    rows=[]
    for l in Path(log).read_text().splitlines():
        if l.startswith('walk lap '):
            p=l.split()
            assert p[-2:]==['0','0']
            laps[int(p[2])]=(int(p[4]),float(p[5]))
        if not l.startswith('walkframe '):continue
        p=l.split()
        assert len(p)==len(fields)+2
        r=dict(zip(fields,[float(v) if '.' in v else int(v) for v in p[1:-1]]))
        r['run']=run
        r['ms']=round(r['pre']+r['draw']+r['swap'],4)
        assert r['ms']>0 and all(math.isfinite(v) for v in r.values())
        r['bits']=p[-1]
        rows.append(r)
    for lap in [0,1]:
        a=[r for r in rows if r['lap']==lap]
        n,ms=laps[lap]
        print('run',run,'lap',lap,len(a),n,'ms',round(sum(r['ms'] for r in a)),ms)
        assert len(a)==n and abs(sum(r['ms'] for r in a)-ms)<100
        assert all(r['tick']>=s['tick'] for r,s in zip(a[1:],a))
    return rows
rows=[r for i,f in enumerate(sys.argv[3:],1) for r in read(f,i)]
def stats(a):
    s=sorted(r['ms'] for r in a)
    return dict(n=len(a),fps=round(1000/mean(s),2),p95=round(s[math.ceil(.95*len(a))-1],2),worst=round(max(s),2),
      over33=sum(v>=33.333 for v in s),**{k:round(mean(r[k] for r in a),2) for k in ('pre','draw','swap','select','opaque','late','issued','sprites','replaced','changes','bytes')})
def ids(bits):
    n=int.from_bytes(bytes.fromhex(bits),'little')
    while n:
        bit=n&-n;yield bit.bit_length()-1;n-=bit
lod=[r for r in rows if r['lap']]
for r in lod:r['ids']=list(ids(r['bits']))
for lap in (0,1):
    a=[r for r in rows if r['lap']==lap]
    print('lap',lap,stats(a))
    for r in sorted(a,key=lambda r:-r['ms'])[:6]:print(*(r[k] for k in 'run goal tick x z ms pre draw swap issued sprites changes bytes'.split()))
zones=[]
for size in [4,8,16,32]:
    # Camera volume: square XZ cell and 8 m height slice. Conservative near
    # and far distances to the bounding sphere over the entire cell.
    step=(size,8,size);prev=None;cross=total=stable=0
    cache={}
    for r in lod:
        eye=[r[k]*.0254 for k in ('cx','cy','cz')]
        cell=tuple(math.floor(a/b) for a,b in zip(eye,step))
        key=(r['run'],cell)
        if prev and prev[0]==key[0] and prev!=key:cross+=1
        prev=key
        center=tuple((a+.5)*b for a,b in zip(cell,step))
        for i in r['ids']:
            total+=1
            if (cell,i) not in cache:
                x,y,z,rad=spheres[i]
                delta=[abs(a-b) for a,b in zip(center,(x,y,z))]
                near=math.sqrt(sum(max(0,d-w/2)**2 for d,w in zip(delta,step)))-rad
                far=math.sqrt(sum((d+w/2)**2 for d,w in zip(delta,step)))-rad
                cache[cell,i]=not any(near<=t+4 and far>=t-4 for t in (60,95,140))
            stable+=cache[cell,i]
    assert total>0
    zones.append(dict(cell_m=size,cells=len({c for c,i in cache}),switches=cross,candidates=total,
                      fixed_pct=round(100*stable/total,2),dynamic_per_frame=round((total-stable)/len(lod),2),
                      checks_per_frame=round(total/len(lod),2),KB_per_100m_square=round(math.ceil(100/size)**2*1314/1024,1)))
print(zones)
write('zones.csv',zones)
for r in rows:
    r.pop('bits');r.pop('ids',None)
write('frames.csv',rows)
write('laps.csv',[dict(run=i,lap=l,**stats([r for r in rows if r['run']==i and r['lap']==l]))
                  for i in sorted(set(r['run'] for r in rows)) for l in (0,1)])
def section(r):
    g=r['goal']
    if g<=1:return '01 Улица, старт' if r['x']<-500 else '02 Улица, вторая половина'
    return next(name for end,name in [(5,'03 Больница'),(10,'04 К набережной'),(13,'05 Спуск'),(18,'06 Гавань'),(24,'07 Выезд из гавани'),(28,'08 Огонь'),(32,'09 Подъём'),(34,'10 Финиш')] if g<=end)
parts=defaultdict(list)
bins=defaultdict(list)
for r in rows:
    parts[section(r),r['lap']].append(r)
    bins[math.floor(r['x']*.0254/8),math.floor(r['z']*.0254/8),r['lap']].append(r)
segments=[dict(section=k,lap=l,**stats(a)) for (k,l),a in sorted(parts.items())]
write('segments.csv',segments)
for a in segments:print(a['section'],a['lap'],*(a[k] for k in 'fps p95 worst over33 pre draw swap'.split()))
cells=[]
for (x,z,l),a in sorted(bins.items()):
    runs=[stats([r for r in a if r['run']==i])['fps'] for i in sorted(set(r['run'] for r in a))]
    cells.append(dict(x=x*8,z=z*8,lap=l,section=section(a[len(a)//2]),runs=' / '.join(map(str,runs)),**stats(a)))
write('cells.csv',cells)
for a in sorted([a for a in cells if a['lap'] and a['n']>=35],key=lambda a:a['fps'])[:5]:
    print('cell',*(a[k] for k in 'section x z n fps runs p95 worst pre draw swap'.split()))
html="""<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Бостон · THUG2</title>
<style>body{background:#101820;color:#eee;font:16px system-ui;margin:3% auto;padding:0 12px;max-width:1070px}
header,section{display:flex;justify-content:space-between;align-items:center;gap:12px}article{width:49%}
svg{width:100%;background:#172530;border-radius:10px}rect:hover{stroke:white;cursor:pointer}
select{font:inherit;padding:5px;border-radius:6px}p,small{color:#b4c7d6}table{width:100%;font-variant-numeric:tabular-nums}
td,th{text-align:right;padding:6px;border-bottom:1px solid #334654}td:first-child,th:first-child{text-align:left}
#info{min-height:60px;margin-top:12px}span{margin-right:16px} @media(max-width:680px){section{display:block}article{width:100%}body{font-size:13px}}</style>
<header><h2>Бостон · iPad 4</h2><select id="metric"><option value="fps">Средний FPS</option><option value="p95">P95, мс</option><option value="worst">Максимум, мс</option></select></header>
<p>2048 × 1536 · Вид сверху · Ячейка 8 × 8 м · Старт вверху слева, движение вправо. Выбери участок для сравнения.</p>
<div id="legend"></div><section><article><h3>Исходная геометрия</h3><svg viewBox="-80 -48 152 160"></svg></article>
<article><h3>LOD и дымка</h3><svg viewBox="-80 -48 152 160"></svg></article></section>
<div id="info"></div>
<table><thead><tr><th>Участок</th><th>FPS исходный</th><th>FPS LOD</th><th>P95 LOD, мс</th><th>Макс. LOD, мс</th></tr></thead><tbody></tbody></table>
<p>FPS рассчитан по суммарному времени кадров. P95 — время, в которое укладывается 95% кадров. Все проходы по одной ячейке объединены. Координаты X/Z в метрах от начала координат уровня.</p>
<script>
const cells=CELLS, seg=SEGMENTS, metric=document.querySelector('select'), colors=['#55ce9d','#e3d573','#ff934b','#ff5159'];
function show(c){
 document.querySelectorAll('rect').forEach(r=>r.style.stroke=r.dataset.id===c.x+','+c.z?'white':'none');
 document.querySelector('#info').innerHTML=c.section+' · X '+c.x+'…'+(c.x+8)+' м, Z '+c.z+'…'+(c.z+8)+' м'+cells.filter(d=>d.x===c.x&&d.z===c.z).map(d=>'<br>'+(d.lap?'LOD':'Исходный')+' · '+d.n+' кадров · '+d.fps+' FPS ('+d.runs+') · P95 '+d.p95+' мс · пик '+d.worst+' мс · до рисования / рисование / swap в среднем '+d.pre+' / '+d.draw+' / '+d.swap+' мс').join('');
}
function draw(){
 const m=metric.value, fps=m==='fps', cuts=fps?[57,50,45]:m==='p95'?[18,22,28]:[25,33,45];
 document.querySelector('#legend').innerHTML=(fps?['≥57','50–57','45–50','<45']:['<'+cuts[0],cuts[0]+'–'+cuts[1],cuts[1]+'–'+cuts[2],'≥'+cuts[2]]).map((s,i)=>'<span style="color:'+colors[i]+'">■ '+s+'</span>').join('');
 document.querySelectorAll('svg').forEach((svg,i)=>{
 svg.innerHTML='';
 for(const c of cells.filter(d=>d.lap===i)){
 let r=document.createElementNS('http://www.w3.org/2000/svg','rect');
 for (const [k,v] of Object.entries({x:c.x,y:c.z,width:7.7,height:7.7,rx:.7,fill:colors[cuts.filter(t=>fps?c[m]<t:c[m]>=t).length]}))r.setAttribute(k,v);
 r.dataset.id=c.x+','+c.z;r.onmouseenter=r.onclick=()=>show(c);svg.appendChild(r);
 }
 svg.insertAdjacentHTML('beforeend','<g fill="#c6d9e8" font-size="4"><text x="-64" y="-35">Старт →</text><text x="-17" y="-22">Улица</text><text x="15" y="6">Больница</text><text x="-37" y="34">Огонь</text><text x="-7" y="93">Гавань</text></g>');
 });
 show(cells.filter(c=>c.lap&&c.n>=35).sort((a,b)=>a.fps-b.fps)[0]);
}
document.querySelector('tbody').innerHTML=seg.filter(c=>c.lap).map(c=>'<tr>'+[c.section,seg.find(s=>!s.lap&&s.section===c.section)?.fps,c.fps,c.p95,c.worst].map(v=>'<td>'+v+'</td>').join('')+'</tr>').join('');
metric.onchange=draw;draw();
</script>"""
(out/'map.html').write_text(html.replace('CELLS',json.dumps(cells)).replace('SEGMENTS',json.dumps(segments)))
