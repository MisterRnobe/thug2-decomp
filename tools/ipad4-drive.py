"""Boston dynamic LOD paired route. Usage: python3 tools/ipad4-drive.py run.log"""
from pathlib import Path
import math,sys,csv

def require(test,reason):
    if not test: raise ValueError(reason)

def report(log):
    data=log.read_text().splitlines()
    require('isolate done J 30' in data,'Incomplete route')
    starts=[l for l in data if l.startswith('drive start errors=')]
    require(len(starts)==1, 'missing startup diagnostics')
    initial=int(starts[0].split('=')[-1])
    print("startup counter",initial)
    checks=[l for l in data if l.startswith('drive validation ')]
    require(checks==[f'drive validation {i} startup={initial} cumulative={initial}' for i in range(30)],
            'errors changed during route')
    positions={}
    results={}
    for line in data:
        if line.startswith('drive position '):
            _,_,i,p,*xyz=line.split()
            positions[int(i),int(p)]=tuple(map(float,xyz))
        if not line.startswith('drive result '): continue
        _,_,leg,name,mode,ticks,drawn,swaps,ms,*fields=line.split()
        i,m=int(leg),int(mode)
        passes,a,b,c,changed,uploads,size,overflow,errors=map(int,fields)
        require(not errors and not overflow and i not in results and m==1-(((i//2)^i)&1),line)
        require(int(ticks)==240 and int(swaps)>0 and float(ms)>0,line)
        require((passes>0)==bool(m) and (m or not any(map(int,fields))),line)
        results[i]=dict(section=name,mode=m,frames=int(swaps),drawn=int(drawn),ms=float(ms),
                        fps=round(1000*int(swaps)/float(ms),2),passes=passes,lod1=a,lod2=b,lod3=c,
                        switches=changed,uploads=uploads,bytes=size)
    require(set(results)==set(range(30)),'missing leg')
    def aggregate(rows):
        return 1000*sum(r['frames'] for r in rows)/sum(r['ms'] for r in rows)
    print('section original_fps lod_fps change end_gap_m replaced_per_pass switches uploads')
    for i in range(0,30,2):
        a,b=sorted((results[i],results[i+1]),key=lambda v:v['mode'])
        require(a['section']==b['section'],i)
        dist=math.dist(positions[i,299],positions[i+1,299])*.0254
        for r in (a,b):
            r['start_gap_m']=round(math.dist(positions[i,60],positions[i+1,60])*.0254,2)
            r['end_gap_m']=round(dist,2)
        print(a['section'],a['fps'],b['fps'],round(b['fps']-a['fps'],2),round(dist,2),
              round(sum(b['lod'+str(n)] for n in range(1,4))/b['passes'],1),b['switches'],b['uploads'])
    for m in range(2):
        rows=[r for r in results.values() if r['mode']==m]
        print('all',m,round(aggregate(rows),2),'fps',sum(r['frames'] for r in rows),'frames',
              sum(r['switches'] for r in rows),'switches',sum(r['uploads'] for r in rows),'uploads',
              sum(r['bytes'] for r in rows),'bytes')
    close=[r for r in results.values() if max(r['start_gap_m'],r['end_gap_m'])<=2]
    if close:
        print('endpoints within 2m',len(close)//2,'pairs',*(round(aggregate([r for r in close if r['mode']==m]),2) for m in range(2)))
    with log.with_suffix('.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=results[0])
        writer.writeheader()
        writer.writerows(results.values())

if __name__=='__main__':report(Path(sys.argv[1]))
