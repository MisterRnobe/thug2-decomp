// ARMv7 replay. No UIKit, GL or game runtime. Camera faces along horizontal rider direction.
#include <arm_neon.h>
#include <mach/mach_time.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
struct V{float x,y,z;};
V sub(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
struct Tri{V a,b,c;};
struct Input{V lo,hi;int pixels;unsigned id,skip,n;};
struct Box{V center,extent;int pixels;unsigned id;};
struct Cam{V eye,rider;unsigned n;} cam;
static_assert(sizeof(Input)==40&&sizeof(Cam)==28,"ABI");
static Box boxes[4096];static Tri tris[100000];
static int nb,nt,w,h,top,offsets[7];
static float zbuf[256*192*2] __attribute__((aligned(64)));
static float dx,dz,focal; static bool distant;
static unsigned char rejected[4096];
static double ms;
static inline int mini(int a,int b){return a<b?a:b;}
static inline int maxi(int a,int b){return a>b?a:b;}
static inline float low(float a,float b){return a<b?a:b;}
static inline float high(float a,float b){return a>b?a:b;}
static inline V transform(V p){
 V a=sub(p,cam.eye);return {a.x*dz-a.z*dx,a.y,a.z*dz+a.x*dx};
}
static inline V project(V a){
 float r=1.f/a.z;
 return {a.x*focal*r+.5f*w,a.y*focal*r+.5f*h,r};
}
struct Edge{float x,y,c;};
static inline Edge edge(V a,V b){
 float x=a.y-b.y,y=b.x-a.x;
 return {x,y,-x*a.x-y*a.y};
}
static inline float eval(Edge e,float x,float y){return (e.x*x+e.y*y)+e.c;}
static inline float32x4_t eval4(Edge e,float32x4_t x,float y){
 return vaddq_f32(vaddq_f32(vmulq_n_f32(x,e.x),vdupq_n_f32(e.y*y)),vdupq_n_f32(e.c));
}
template<bool simd> static inline void raster(V a,V b,V c,bool strict){
 a=project(a);b=project(b);c=project(c);
 Edge u=edge(b,c),v=edge(c,a),s=edge(a,b);
 float det=eval(s,c.x,c.y);
 if(det<2.f)return;
 int l=maxi(0,int(low(a.x,low(b.x,c.x)))),r=mini(w-1,int(high(a.x,high(b.x,c.x))));
 int y0=maxi(0,int(low(a.y,low(b.y,c.y)))),y1=mini(h-1,int(high(a.y,high(b.y,c.y))));
 if(l>r||y0>y1)return;
 float inv=1.f/det;
 Edge d{(u.x*a.z+v.x*b.z+s.x*c.z)*inv,(u.y*a.z+v.y*b.z+s.y*c.z)*inv,(u.c*a.z+v.c*b.z+s.c*c.z)*inv};
 if(strict){
    u.c-=.5f*(fabsf(u.x)+fabsf(u.y));v.c-=.5f*(fabsf(v.x)+fabsf(v.y));s.c-=.5f*(fabsf(s.x)+fabsf(s.y));
    d.c-=.5f*(fabsf(d.x)+fabsf(d.y));
 }
 for(int j=y0;j<=y1;++j){
    float y=j+.5f;float* p=zbuf+j*w;
    if(simd){
        const float32x4_t shift={.5f,1.5f,2.5f,3.5f};
        for(int i=l&~3;i<=r;i+=4){
            float32x4_t x=vaddq_f32(shift,vdupq_n_f32(float(i)));
            float32x4_t e=vminq_f32(eval4(u,x,y),vminq_f32(eval4(v,x,y),eval4(s,x,y)));
            float32x4_t old=vld1q_f32(p+i);
            vst1q_f32(p+i,vbslq_f32(vcgeq_f32(e,vdupq_n_f32(0)),vmaxq_f32(old,eval4(d,x,y)),old));
        }
    }else{
        for(int i=l;i<=r;i++){
            float x=i+.5f;
            if(eval(u,x,y)>=0&&eval(v,x,y)>=0&&eval(s,x,y)>=0)p[i]=high(p[i],eval(d,x,y));
        }
    }
 }
}
static bool clipNear;
template<bool simd> static inline void draw(Tri t,bool strict){
 V a=transform(t.a),b=transform(t.b),c=transform(t.c);
 const float farZ=high(a.z,high(b.z,c.z));
 constexpr float plane=12;
 if(farZ<plane || (!distant && farZ>2362))return;
 if(low(a.z,low(b.z,c.z))>=plane){raster<simd>(a,b,c,strict);return;}
 if(!clipNear)return;
 // Clip in view space before perspective division. Preserve winding.
 V poly[4],prev=c;
 int n=0;
 const V verts[]={a,b,c};
 for(auto v:verts){
    if((prev.z<plane)!=(v.z<plane)){
        const V p=prev.z<plane?prev:v,q=prev.z<plane?v:prev;
        float u=(plane-p.z)/(q.z-p.z);
        poly[n++]={p.x+(q.x-p.x)*u,p.y+(q.y-p.y)*u,plane};
    }
    if(v.z>=plane)poly[n++]=v;
    prev=v;
 }
 for(int j=2;j<n;++j)raster<simd>(poly[0],poly[j-1],poly[j],strict);
}
template<bool simd> static void reduce(){
 for(int k=1;k<=top;k++){
    int W=w>>k,H=h>>k;
    float *out=zbuf+offsets[k];
    for(int y=0;y<H;y++){
        float* a=zbuf+offsets[k-1]+4*W*y;float* b=a+2*W;
        if(simd){
            for(int i=0;i<2*W;i+=4){
                auto q=vminq_f32(vld1q_f32(a+i),vld1q_f32(b+i));
                vst1_f32(out,vpmin_f32(vget_low_f32(q),vget_high_f32(q)));out+=2;
            }
        }else for(int i=0;i<2*W;i+=2)*out++=low(low(a[i],a[i+1]),low(b[i],b[i+1]));
    }
 }
}
static inline bool hidden(const Box& box,bool pyramid,int pad){
 V a=transform(box.center),b=box.extent;
 float ex=fabsf(dz)*b.x+fabsf(dx)*b.z,ez=fabsf(dx)*b.x+fabsf(dz)*b.z;
 float nearZ=a.z-ez;
 if(nearZ<=40)return false;
 float m=focal/nearZ,n=focal/(a.z+ez);
 float l=a.x-ex,r=a.x+ex,t=a.y-b.y,u=a.y+b.y;
 float x0=l*(l<0?m:n)+w*.5f,x1=r*(r>0?m:n)+w*.5f;
 float y0=t*(t<0?m:n)+h*.5f,y1=u*(u>0?m:n)+h*.5f;
 if(x0<pad||y0<pad||x1>=w-pad||y1>=h-pad)return false;
 int L=int(x0)-pad,R=int(x1)+pad,T=int(y0)-pad,B=int(y1)+pad,k=0;
 if(pyramid){
    int span=maxi(R-L,B-T);
    while(span>=4 && k<top){span>>=1;++k;}
    L>>=k;R>>=k;T>>=k;B>>=k;
 }
 float limit=1.f/(nearZ-40.f);
 for(int y=T;y<=B;y++){
    float* row=zbuf+offsets[k]+(w>>k)*y;
    for(int x=L;x<=R;x++)if(row[x]<=limit)return false;
 }
 return true;
}
struct Sample{double total,raster,build,query;};
template<bool simd> __attribute__((noinline)) Sample run(bool pyramid,bool strict){
 auto start=mach_absolute_time();
 memset(zbuf,0,w*h*sizeof(float));
 for(int i=0;i<nt;i++)draw<simd>(tris[i],strict);
 auto mid=mach_absolute_time();
 if(pyramid)reduce<simd>();
 auto end=mach_absolute_time();
 for(int i=0;i<nb;i++)rejected[i]=hidden(boxes[i],pyramid,strict?0:1);
 auto finish=mach_absolute_time();
 return {(finish-start)*ms,(mid-start)*ms,(end-mid)*ms,(finish-end)*ms};
}
static int cmp(const void*a,const void*b){
 double x=((const Sample*)a)->total,y=((const Sample*)b)->total;return (x>y)-(x<y);
}
static void load(const char* path,bool pvs){
 FILE* f=fopen(path,"rb");if(!f||!fread(&cam,sizeof(cam),1,f)||cam.n>4096)exit(2);
 nb=nt=0;
 for(unsigned i=0;i<cam.n;i++){
    Input in;if(!fread(&in,sizeof(in),1,f)||in.n>100000)exit(3);
    if(!(pvs&&in.skip)){
        V e=sub(in.hi,in.lo);e={e.x/2,e.y/2,e.z/2};
        boxes[nb++]={sub(in.hi,e),e,in.pixels,in.id};
    }
    for(unsigned j=0;j<in.n;j++){
        Tri t;if(!fread(&t,sizeof(t),1,f)||nt>=100000)exit(4);
        if(pvs&&in.skip)continue;
        V a=sub(t.b,t.a),b=sub(t.c,t.a);
        V c{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
        // Offline blocker proxy: triangles at least one square metre.
        if(c.x*c.x+c.y*c.y+c.z*c.z>3100.f*3100.f)tris[nt++]=t;
    }
 }
 fclose(f);
 V v=sub(cam.rider,cam.eye);float len=sqrtf(v.x*v.x+v.z*v.z);
 if(len<.1f)exit(5);dx=v.x/len;dz=v.z/len;
}
int main(int argc,char**argv){
 mach_timebase_info_data_t tb;mach_timebase_info(&tb);ms=1e-6*tb.numer/tb.denom;
 puts("file,pvs,far,width,clip,strict,hiz,neon,boxes,triangles,zero,removed,bad,pixels,unknown,median_ms,p95_ms,raster_ms,build_ms,query_ms,signature");
 for(int arg=1;arg<argc;arg++)for(int pvs=1;pvs<=1;pvs++){
    load(argv[arg],pvs);
    for(int farMode=0;farMode<=1;farMode++)for(w=128;w<=128;w*=2)for(int mode=0;mode<=1;++mode){
        clipNear=mode;
        distant=farMode;h=w*3/4;focal=w*.35f;top=0;
        while((w>>top)>4){offsets[top+1]=offsets[top]+(w>>top)*(h>>top);top++;}
        for(int strict=0;strict<=1;strict++)for(int pyramid=0;pyramid<=0;pyramid++)for(int simd=1;simd<=1;simd++){
            Sample samples[31];
            for(int i=-4;i<31;i++){
                Sample s=simd?run<true>(pyramid,strict):run<false>(pyramid,strict);
                if(i>=0)samples[i]=s;
            }
            qsort(samples,31,sizeof(Sample),cmp);
            int zeros=0,cut=0,bad=0,px=0,unknown=0;unsigned sig=0;
            for(int i=0;i<nb;i++){
                int n=boxes[i].pixels;zeros+=n==0;
                if(!rejected[i])continue;
                sig=sig*16777619u+boxes[i].id;
                if(n<0)unknown++;else if(n>0){bad++;px+=n;}else cut++;
            }
            Sample a=samples[15];
            printf("%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.5f,%.5f,%.5f,%.5f,%.5f,%u\n",argv[arg],pvs,farMode,w,mode,strict,pyramid,simd,nb,nt,zeros,cut,bad,px,unknown,a.total,samples[29].total,a.raster,a.build,a.query,sig);
        }
    }
    fflush(stdout);
 }
}
