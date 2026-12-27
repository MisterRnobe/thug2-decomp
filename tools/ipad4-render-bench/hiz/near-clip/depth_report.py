import sys,pathlib,zlib
D=pathlib.Path(sys.argv[1])
dest=pathlib.Path(sys.argv[2])
sys.path.insert(0,str(D))
from collections import Counter
dest.mkdir(exist_ok=True,parents=True)
from reader import *
import itertools
eye,owned,query,mat,cull,err=list(frames(out/'yellow/run.log'))[0][1:]
orig=list(frames(base/'run.log'))[3][2]
byid={k:j for j,(px,i,k,n) in orig.items()}
m=collections.Counter(tuple(mat[k]) for _,_,k,n in owned.values() if mat[k]).most_common()[0][0]
f=open('out/ipad4/bench/hiz/CTF_Restart_Yellow.bin','rb')
x,y,z,rx,ry,rz,num=struct.unpack('<6fI',f.read(28))
dx,dz=rx-x,rz-z
l=math.hypot(dx,dz);dx/=l;dz/=l
boxes={};proxy={};full={};labels={}
for _ in range(num):
    *b,px,k,skip,n=struct.unpack('<6fiIII',f.read(40))
    ts=list(struct.iter_unpack('<9f',f.read(36*n)))
    if skip or px<0:continue
    j=byid[k];boxes[j]=list(itertools.product(*zip(b[:3],b[3:])))
    proxy[j]=ts;full[j]=tri[orig[j][1]]
    labels[j]=px
assert len(boxes)==538
def big(t):
    a,b,c,d,e,g,i,k,l=t
    d-=a;e-=b;g-=c;i-=a;k-=b;l-=c
    return (e*l-g*k)**2+(g*i-d*l)**2+(d*k-e*i)**2>3100**2
def cam(pt):
    if exact:
        u,v,_,w=project(*pt,m)
        return (-u*W/2,v*H/2,w)
    a,b,c=pt[0]-x,pt[1]-y,pt[2]-z
    return ((a*dz-c*dx)*.35*W,b*.35*W,c*dz+a*dx)
def screen(p):return (p[0]/p[2]+W/2,p[1]/p[2]+H/2,1/p[2])
def raster(t):
    ps=[cam(t[j:j+3]) for j in (0,3,6)]
    if min(p[2] for p in ps)<12:return
    (a,b,z1),(c,d,z2),(e,g,z3)=map(screen,ps)
    det=(c-a)*(g-b)-(d-b)*(e-a)
    if det<2:return
    for v in range(max(0,int(min(b,d,g))),min(H,1+int(max(b,d,g)))):
        for u in range(max(0,int(min(a,c,e))),min(W,1+int(max(a,c,e)))):
            p=((u+.5-a)*(g-b)-(v+.5-b)*(e-a))/det
            q=((v+.5-b)*(c-a)-(u+.5-a)*(d-b))/det
            if min(p,q,1-p-q)>=0:buf[v][u]=max(buf[v][u],z1*(1-p-q)+z2*p+z3*q)
def test(pts,pad=1):
    p=list(map(cam,pts)); near=min(z for a,b,z in p)-40
    if near<=0:return 'near'
    if not exact:p=list(itertools.product(*[(min(col),max(col)) for col in zip(*p)]))
    us,vs,_=zip(*map(screen,p))
    if min(us)<pad or max(us)>=W-pad or min(vs)<pad or max(vs)>=H-pad:return 'edge'
    depth=min(min(buf[y][int(min(us))-pad:int(max(us))+pad+1]) for y in range(int(min(vs))-pad,int(max(vs))+pad+1))
    if not depth:return 'hole'
    if depth<=1/near:return 'depth'
    return 'cut'
W,H=128,96
def png(name,img,scale=5):
    def chunk(t,v):return struct.pack('>I',len(v))+t+v+struct.pack('>I',zlib.crc32(t+v))
    data=b''.join((b'\0'+b''.join(bytes(c)*scale for c in row[::-1]))*scale for row in img[::-1])
    (dest/(name+'.png')).write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>2I5B',len(img[0])*scale,len(img)*scale,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(data))+chunk(b'IEND',b''))
def color(z):
    if not z:return (10,15,28)
    a=max(0,min(1,math.log2(200*z/.0254)/5))
    return (int(34+210*a*a),int(70+175*a),int(142+75*a))
def render(mode):
    global buf
    buf=[[0.]*W for _ in range(H)]
    for j,ts in (proxy if mode<2 else full).items():
        for t in ts:
            if mode==0 and not big(t):continue
            raster(t)
    return buf
def count(b):
    global buf
    buf=b
    return collections.Counter(test(pts) if not labels[j] else 'false' if test(pts)=='cut' else 'visible' for j,pts in boxes.items())
def components(b):
    rem={(u,v) for v,row in enumerate(b) for u,q in enumerate(row) if not q}
    cc=[]
    while rem:
        s=[rem.pop()]
        for u,v in s:
            for a in ((u-1,v),(u+1,v),(u,v-1),(u,v+1)):
                if a in rem:rem.remove(a);s.append(a)
        bound=any(u in (0,W-1) or v in (0,H-1) for u,v in s)
        cc.append((len(s),bound,s))
    return sorted(cc,reverse=True)
def polygons(t,both):
    p=[cam(t[j:j+3]) for j in (0,3,6)]
    prev=p[-1];ps=[]
    for a in p:
        if (a[2]<12)!=(prev[2]<12):
            k=(12-prev[2])/(a[2]-prev[2]);ps.append(tuple(u+(v-u)*k for u,v in zip(prev,a)))
        if a[2]>=12:ps.append(a)
        prev=a
    for j in range(2,len(ps)):
        yield ps[0],ps[j-1],ps[j]
        if both:yield ps[0],ps[j],ps[j-1]
def draw(ps,who,i):
    (a,b,z1),(c,d,z2),(e,g,z3)=map(screen,ps)
    det=(c-a)*(g-b)-(d-b)*(e-a)
    if det<2:return
    for v in range(max(0,int(min(b,d,g))),min(H,1+int(max(b,d,g)))):
        for u in range(max(0,int(min(a,c,e))),min(W,1+int(max(a,c,e)))):
            p=((u+.5-a)*(g-b)-(v+.5-b)*(e-a))/det
            q=((v+.5-b)*(c-a)-(u+.5-a)*(d-b))/det
            if min(p,q,1-p-q)>=0:
                value=z1*(1-p-q)+z2*p+z3*q
                if buf[v][u]<value:buf[v][u]=value;who[v][u]=i

def split4(t):
    a,b,c=t[:3],t[3:6],t[6:]
    def mid(x,y):return tuple((u+v)/2 for u,v in zip(x,y))
    d,e,f=mid(a,b),mid(b,c),mid(c,a)
    return (a+d+f,d+b+e,f+e+c,d+e+f)
for exact in (False,True):
    tag='eye' if exact else 'bench'
    before=render(0)
    print(tag,'original',count(before))
    filled=[row[:] for row in before]
    for n,edge,cells in components(before):
        if not edge and n<=16:
            for u,v in cells:filled[v][u]=1
    print(tag,'fill16',count(filled))
    group={j:ts for j,ts in proxy.items() if names[j]=='g_blockD_64'}
    for level in range(1,5):
        for j in group:proxy[j]=[child for t in proxy[j] for child in split4(t)]
        print(tag,4**level,'pieces',count(render(0)))
    proxy.update(group)
    def clipped(only):
        global buf
        buf=[[0.]*W for _ in range(H)]
        who=[[-1]*W for _ in range(H)]
        changes=Counter()
        for j,ts in proxy.items():
            for t in ts:
                if not big(t):continue
                depths=[cam(t[k:k+3])[2] for k in (0,3,6)]
                if min(depths)<12:
                    if only and names[j]!=only:continue
                    if max(depths)>=12:changes[names[j]]+=1
                for ps in polygons(t,False):draw(ps,who,j)
        print(tag,only or 'all',count(buf),changes.most_common(5))
        return buf,who
    clipped('g_blockD_64')
    after,who=clipped(None)
    fixed=Counter(names[who[v][u]] for v in range(H) for u in range(W) if not before[v][u] and after[v][u])
    print('filled',sum(fixed.values()),fixed.most_common(6))
    def plot(zb):return [[color(q) for q in row] for row in zb]
    left,right=plot(before),plot(after)
    extra=[[((255,118,63) if not before[v][u] else (255,195,79)) if q>before[v][u]+1e-7 else color(q) for u,q in enumerate(row)] for v,row in enumerate(after)]
    png(tag+'-pair',[b+[(249,249,249)]*2+a for a,b in zip(left,right)],4)
    png(tag+'-difference',extra,6)
    with (dest/(tag+'-depth.csv')).open('w') as stream:
        writer=csv.writer(stream);writer.writerow(['x','y','before_m','after_m','after_sector'])
        for v in range(H):
            for u in range(W):
                writer.writerow([W-1-u,H-1-v,*[round(.0254/b[v][u],4) if b[v][u] else '' for b in (before,after)],names.get(who[v][u],'')])
