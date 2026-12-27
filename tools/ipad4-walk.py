"""Validate the continuous Boston on-foot route and compare both laps."""
import math
from pathlib import Path
import sys

def require(ok, reason):
    if not ok:
        raise ValueError(reason)

def report(log):
    lines=log.read_text().splitlines()
    require(any(s.startswith("walk stop complete lap=2 ") for s in lines),"Incomplete route")
    hits=[[],[]]
    starts=[]
    fps=[]
    for line in lines:
        if line.startswith("walk start "):
            _,_,lap,n,*pos=line.split()
            require(int(lap)==len(starts),line)
            starts.append(int(n))
        elif line.startswith("walk hit "):
            _,_,lap,n,t,*xyz=line.split()
            row=hits[int(lap)]
            require(int(n)==len(row)+1 and len(xyz)==3,line)
            row.append((int(t),tuple(map(float,xyz))))
        elif line.startswith("walk lap "):
            _,_,lap,ticks,swaps,ms,metres,passes,changes,uploads,overflow,errors=line.split()
            i=int(lap)
            require(i==len(fps) and int(ticks)==hits[i][-1][0] and int(swaps)>0 and float(ms)>0,line)
            require(len(hits[i])==starts[i]-1 and not int(errors) and not int(overflow),line)
            require(bool(int(passes))==bool(i) and bool(int(uploads))==bool(i),line)
            fps.append(int(swaps)*1000/float(ms))
            print(('original','LOD')[i],metres,'m',round(float(ms)*.001,2),'s',swaps,'frames',round(fps[i],2),'fps',changes,'switches',uploads,'uploads')
    require(len(fps)==2 and starts[0]==starts[1],'Missing lap')
    print('change %+.2f%%'%((fps[1]/fps[0]-1)*100))
    print('max checkpoint difference %.2f m, %d ticks'%(max(math.dist(a[1],b[1]) for a,b in zip(*hits))*.0254,max(abs(a[0]-b[0]) for a,b in zip(*hits))))

if __name__=='__main__':report(Path(sys.argv[1]))
