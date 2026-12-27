#pragma once
#include "state_cache.h"
#include "platform/walk_cache.h"
#include <cstdio>
#include <map>
#include <set>
#include <string>

// Diagnostic I only. Observe post-cache commands, ignoring unknown initial state.
// Validation reads are synchronous: never use these frames for timings.
namespace island::audit {
struct Counts {
    unsigned draws{}, tiny{}, small{}, client{}, blends{}, adjacent{};
    unsigned tex{}, sameTex{}, programs{}, sameProgram{}, fb{}, buffers{}, sameBuffer{};
    unsigned caps{}, sameCap{}, offsetCap{}, sameOffsetCap{}, offsets{}, sameOffset{};
    unsigned uniforms{}, sameUniform{}, checks{}, mismatch{}, errors{};
    std::set<unsigned> textures, shaders;
};
inline Counts counts[3];
inline unsigned phase, frame, calls;
inline bool active;
struct Scope {
    unsigned prior=phase;
    explicit Scope(unsigned p){phase=p;}
    ~Scope(){phase=prior;}
};
inline Counts& c(){return counts[phase];}
inline std::map<unsigned,unsigned> states;
inline std::map<std::pair<unsigned,int>,std::string> values;
inline unsigned unit, program, previousProgram, previousTexture;
inline bool previous, haveOffset;
inline float factor, units;
inline bool repeated(unsigned key,unsigned value){
    auto it=states.find(key);
    bool same=it!=states.end() && it->second==value;
    states[key]=value;
    return same;
}
inline void capability(GLenum cap,bool on){
    bool same=repeated(cap,on);
    ++c().caps; c().sameCap+=same;
    if(cap==GL_POLYGON_OFFSET_FILL){++c().offsetCap;c().sameOffsetCap+=same;}
}
inline void Enable(GLenum cap){capability(cap,true);}
inline void Disable(GLenum cap){capability(cap,false);}
inline void PolygonOffset(float f,float u){
    ++c().offsets;c().sameOffset+=haveOffset && factor==f && units==u;
    factor=f;units=u;haveOffset=true;
}
inline void ActiveTexture(GLenum t){unit=t;}
inline void BindTexture(GLenum target,GLuint id){
    if(target!=GL_TEXTURE_2D)return;
    ++c().tex;c().textures.insert(id);
    if(unit)c().sameTex+=repeated(unit,id);
}
inline void UseProgram(GLuint id){
    ++c().programs;c().sameProgram+=repeated(GL_CURRENT_PROGRAM,id);program=id;
}
inline void BindBuffer(GLenum target,GLuint id){
    ++c().buffers;c().sameBuffer+=repeated(target,id);
}
inline void BindFramebuffer(GLenum,GLuint){++c().fb;}
inline void uniform(int loc,const void* ptr,size_t bytes){
    if(!program || loc<0 || !ptr || !bytes)return;
    auto& old=values[{program,loc}];
    std::string next(static_cast<const char*>(ptr),bytes);
    ++c().uniforms;c().sameUniform+=old==next;
    old=std::move(next);
}
inline void Uniform1i(int l,int i){uniform(l,&i,sizeof i);}
template<class... A> inline void floats(int l,A... a){
    float data[]={float(a)...};uniform(l,data,sizeof data);
}
inline void Uniform1f(int l,float a){floats(l,a);}
inline void Uniform2f(int l,float a,float b){floats(l,a,b);}
inline void Uniform3f(int l,float a,float b,float d){floats(l,a,b,d);}
inline void Uniform4f(int l,float a,float b,float d,float e){floats(l,a,b,d,e);}
inline void vectorValue(int l,int n,const float* ptr,int width,GLboolean=0){
    if(n>0)uniform(l,ptr,size_t(n)*width*sizeof(float));
}
inline void validate(){
    auto check=[](GLenum key,const auto& slot){
        if(!slot.known)return;
        GLint actual=0; glGetIntegerv(key,&actual);++c().checks;
        if(unsigned(actual)!=unsigned(slot.value)){
            if(++c().mismatch<=3)fprintf(stderr,"audit mismatch key=%x cache=%u driver=%d\n",key,unsigned(slot.value),actual);
        }
    };
    auto& s=render::glstate::cache;
    check(GL_CURRENT_PROGRAM,s.program);check(GL_FRAMEBUFFER_BINDING,s.framebuffer);
    check(GL_ARRAY_BUFFER_BINDING,s.vertexBuffer);check(GL_ELEMENT_ARRAY_BUFFER_BINDING,s.indexBuffer);
    check(GL_ACTIVE_TEXTURE,s.unit);check(GL_DEPTH_WRITEMASK,s.depthMask);
    check(GL_BLEND,s.blend);check(GL_CULL_FACE,s.cull);check(GL_DEPTH_TEST,s.depth);
    if(s.unit.known && s.unit.value-GL_TEXTURE0<s.textures.size())
        check(GL_TEXTURE_BINDING_2D,s.textures[s.unit.value-GL_TEXTURE0]);
    if(auto error=glGetError()){++c().errors;fprintf(stderr,"audit error=%x draw=%u\n",error,calls);}
}
inline void draw(int n,bool indexed){
    ++c().draws;c().tiny+=n<=6;c().small+=n<=36;
    c().client+=indexed && states.count(GL_ELEMENT_ARRAY_BUFFER) && !states[GL_ELEMENT_ARRAY_BUFFER];
    c().blends+=states[GL_BLEND]!=0;
    c().shaders.insert(program);
    const auto t=states[GL_TEXTURE0];
    c().adjacent+=previous && program && t && previousProgram==program && previousTexture==t;
    previous=true;previousProgram=program;previousTexture=t;
    if(++calls%32==frame%32)validate();
}
inline void DrawElements(GLenum,int n,GLenum,const void*){draw(n,true);}
inline void DrawArrays(GLenum,int,int n){draw(n,false);}
inline void boundary(){
    static unsigned warmup;
    if(!walk_cache::auditing || ++warmup<=30)return;
    if(active){
        if(glGetError())++c().errors;
        for(unsigned i=0;i<3;i++){
            const auto& s=counts[i];
            fprintf(stderr,"audit frame=%u phase=%u draws=%u tiny=%u small=%u client=%u blend=%u adjacent=%u tex=%u sameTex=%u unique=%u programs=%u sameProgram=%u shaders=%u fb=%u buffers=%u sameBuffer=%u caps=%u sameCap=%u poly=%u samePoly=%u offset=%u sameOffset=%u uniforms=%u sameUniform=%u checks=%u mismatch=%u errors=%u\n",
                frame,i,s.draws,s.tiny,s.small,s.client,s.blends,s.adjacent,s.tex,s.sameTex,unsigned(s.textures.size()),s.programs,s.sameProgram,unsigned(s.shaders.size()),s.fb,s.buffers,s.sameBuffer,s.caps,s.sameCap,s.offsetCap,s.sameOffsetCap,s.offsets,s.sameOffset,s.uniforms,s.sameUniform,s.checks,s.mismatch,s.errors);
        }
    }
    active=++frame<=32;
    if(!active){walk_cache::auditing=false;fprintf(stderr,"audit complete\n");return;}
    for(auto& s:counts)s={};
    states.clear();values.clear();previous=haveOffset=false;calls=program=unit=0;
}
template<auto Watch,class F,class... A> inline void invoke(F fn,A... a){
    if(active && !dry)Watch(a...);
    fn(a...);
}
}
