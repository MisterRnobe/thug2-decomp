#include <fstream>
#include <string>
#define ISOLATE_IMPL
#include "platform/cube_visibility.h"
#include "platform/route_atlas.h"
#include "platform/mesh_inventory.h"
#include "render_mobile/world.h"
#ifdef IPAD_BOXES
#include "platform/boxes.h"
#include "platform/walk_cache.h"
#endif

#ifdef IPAD_FAR
#include "platform/far.h"
#include "render_mobile/mobile_range.h"
#endif
#include "render_mobile/gles/isolate_calls.h"
#include "render_mobile/gles/state_cache.h"
#include "platform/sdl_window.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cstring>
#ifdef IPAD_TRIPLE
#include <mach/mach.h>
#include <pthread.h>
#endif

namespace island {
#ifdef IPAD_FACADES
#include "coverage.inl"
#endif
namespace {
GLuint drawable, substitute, originalDepth, scaledDepth;
unsigned width=2048, height=1536;
bool onMain;
constexpr size_t limit=24*1024*1024;
size_t bytes;
bool own(size_t n) {
    if (n>limit-bytes) { ++errors; return false; }
    bytes+=n;
    return true;
}
void bind(GLenum kind,GLuint id) {
    onMain=id==drawable;
    glBindFramebuffer(kind,onMain && substitute ? substitute : id);
}
}
void texture(GLenum kind,GLuint id) {
    if (dry) return;
    if (recording) tape.emplace_back([=]{
        glBindTexture(kind,scaledDepth && id==originalDepth ? scaledDepth : id);
    });
    glBindTexture(kind,id);
}
void target(GLenum kind,GLuint id) {
    if (dry) return;
    if (recording) tape.emplace_back([=]{ bind(kind,id); });
    if(substitute)bind(kind,id);else glBindFramebuffer(kind,id);
}
void rect(bool scissor,GLint x,GLint y,GLsizei w,GLsizei h) {
    if (dry) return;
    auto fn=scissor ? glScissor : glViewport;
    if (recording) tape.emplace_back([=]{
        if (onMain && substitute)
            fn(x*int(width)/2048,y*int(height)/1536,w*int(width)/2048,h*int(height)/1536);
        else fn(x,y,w,h);
    });
    if(substitute && onMain)
        fn(x*int(width)/2048,y*int(height)/1536,w*int(width)/2048,h*int(height)/1536);
    else fn(x,y,w,h);
}
void discard(GLenum target,GLsizei n,const GLenum* ids) {
    if (dry) return;
    if (recording) tape.emplace_back([=,a=std::vector<GLenum>(ids,ids+n)]{
        glDiscardFramebufferEXT(target,n,a.data());
    });
    glDiscardFramebufferEXT(target,n,ids);
}
void uniform(GLint loc,GLsizei n,const GLfloat* data,int size,GLboolean transpose) {
    if (dry) return;
    auto issue=[=](const GLfloat* p){
        if (size==16) glUniformMatrix4fv(loc,n,transpose,p);
        else if (size==4) glUniform4fv(loc,n,p);
        else glUniform3fv(loc,n,p);
    };
    if (recording && own(n*size*sizeof(float)))
        tape.emplace_back([issue,v=std::vector<float>(data,data+n*size)]{ issue(v.data()); });
    issue(data);
}
void attrib(GLuint i,GLint n,GLenum type,GLboolean norm,GLsizei stride,const void* ptr) {
    if (dry) return;
    if (recording) {
        GLint vbo=0;
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&vbo);
        if (vbo) tape.emplace_back([=]{glVertexAttribPointer(i,n,type,norm,stride,ptr);});
    }
    glVertexAttribPointer(i,n,type,norm,stride,ptr);
}
// Resolve enabled client attributes at draw, while their stack storage is
// still alive. Copy only referenced records, never padding after a stream.
static void clients(int first,int count,const GLushort* indices,bool gpuIndices) {
    GLint bound=0, slots=0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&bound);
    glGetIntegerv(GL_MAX_VERTEX_ATTRIBS,&slots);
    // Enabled but unused slots can still point at an earlier stack frame.
    GLint program=0, attrs=0;
    glGetIntegerv(GL_CURRENT_PROGRAM,&program);
    glGetProgramiv(program,GL_ACTIVE_ATTRIBUTES,&attrs);
    unsigned used=0;
    for (GLint j=0;j<attrs;j++) {
        char label[128]{};
        GLint count=0;
        GLenum kind=0;
        glGetActiveAttrib(program,j,sizeof(label),nullptr,&count,&kind,label);
        int slot=glGetAttribLocation(program,label);
        if (slot>=0 && slot<32) used|=1u<<slot;
    }
    bool changed=false;
    for (int i=0;i<slots;i++) {
        if (i>=32 || !(used & (1u<<i))) continue;
        auto get=[i](GLenum what){GLint v=0; glGetVertexAttribiv(i,what,&v); return v;};
        if (!get(GL_VERTEX_ATTRIB_ARRAY_ENABLED) || get(GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING)) continue;
        void* p=nullptr;
        glGetVertexAttribPointerv(i,GL_VERTEX_ATTRIB_ARRAY_POINTER,&p);
        if (!p || gpuIndices) { ++errors; return; }
        const int n=get(GL_VERTEX_ATTRIB_ARRAY_SIZE), type=get(GL_VERTEX_ATTRIB_ARRAY_TYPE);
        const int norm=get(GL_VERTEX_ATTRIB_ARRAY_NORMALIZED);
        const int unit=type==GL_UNSIGNED_BYTE || type==GL_BYTE ? 1 :
                       type==GL_UNSIGNED_SHORT || type==GL_SHORT ? 2 : 4;
        const int size=n*unit;
        const int stride=std::max(size,get(GL_VERTEX_ATTRIB_ARRAY_STRIDE));
        int end=indices ? 1+*std::max_element(indices,indices+count) : first+count;
        if (end<=0 || end>65536 || !own(end*size)) { ++errors; return; }
        std::vector<unsigned char> data(end*size);
        for (int k=0;k<count;k++) {
            int j=indices ? indices[k] : first+k;
            std::memcpy(data.data()+j*size,static_cast<unsigned char*>(p)+j*stride,size);
        }
        if (!changed) tape.emplace_back([]{glBindBuffer(GL_ARRAY_BUFFER,0);});
        changed=true;
        tape.emplace_back([=,v=std::move(data)]{glVertexAttribPointer(i,n,type,norm,size,v.data());});
    }
    if (changed) tape.emplace_back([=]{glBindBuffer(GL_ARRAY_BUFFER,bound);});
}
void arrays(GLenum kind,GLint first,GLsizei n) {
    if (burst) {
        ++draws;
        if (arch::decal) ++arch::solidCalls;
        auto& blend=render::glstate::cache.blend;
        if(arch::running && blend.known && blend.value) ++arch::blended;
    }
    if (dry) return;
#ifdef IPAD_FACADES
    if(inventory::current)inventory::tag();
    if(seven::current==seven::skip)return;
    if(seven::current==seven::empty)n=0;
    if(seven::current==seven::one)n=std::min(n,3);
    if(burst){
        seven::vertices+=n;
        if(substitute && onMain)++seven::scaledCalls;
    }
#endif
    if (recording && n>0) {
        clients(first,n,nullptr,false);
        tape.emplace_back([=]{glDrawArrays(kind,first,n);});
    }
#ifdef IPAD_FACADES
    inventory::coverage([&]{glDrawArrays(kind,first,n);});
#endif
    glDrawArrays(kind,first,n);
}
void elements(GLenum kind,GLsizei n,GLenum type,const void* addr) {
    if (burst) {
        ++draws;
        if (arch::decal) ++arch::solidCalls;
        auto& blend=render::glstate::cache.blend;
        if(arch::running && blend.known && blend.value) ++arch::blended;
    }
    if (dry) return;
#ifdef IPAD_FACADES
    if(inventory::current)inventory::tag();
    if(seven::current==seven::skip)return;
    if(seven::current==seven::empty)n=0;
    if(seven::current==seven::one)n=std::min(n,3);
    if(burst){
        seven::vertices+=n;
        if(substitute && onMain)++seven::scaledCalls;
    }
#endif
    if (recording && n>0) {
        GLint ebo=0;
        glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&ebo);
        if (ebo) {
            clients(0,n,nullptr,true);
            tape.emplace_back([=]{glDrawElements(kind,n,type,addr);});
        } else if (type==GL_UNSIGNED_SHORT && addr && own(n*2)) {
            auto* p=static_cast<const GLushort*>(addr);
            clients(0,n,p,false);
            tape.emplace_back([=,v=std::vector<GLushort>(p,p+n)]{glDrawElements(kind,n,type,v.data());});
        } else ++errors;
    }
#ifdef IPAD_FACADES
    inventory::coverage([&]{glDrawElements(kind,n,type,addr);});
#endif
    glDrawElements(kind,n,type,addr);
}
} // namespace island

namespace render::mobile {
void packet_frame(bool first);
void packet_end();
}
namespace island {
using Pixels=std::array<unsigned char,16*16*4*9>;
static Pixels sample() {
    Pixels pixels{};
    int n=0;
    for (int y:{192,768,1344}) for (int x:{256,1024,1792}) {
        glReadPixels(x,y,16,16,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data()+n);
        n+=16*16*4;
    }
    return pixels;
}
static Pixels reference;
static bool takeSample;
static unsigned difference;
static void check() {
    const auto test=sample();
    for (size_t i=0;i<test.size();i+=4)
        if (std::abs(int(test[i])-reference[i])>4 || std::abs(int(test[i+1])-reference[i+1])>4 ||
            std::abs(int(test[i+2])-reference[i+2])>4) ++difference;
}
void beforeSwap(unsigned id) {
#ifdef IPAD_BOXES
    if(boxes::capture>=0){
        std::vector<unsigned char> rgba(2048*1536*4);
        glReadPixels(0,0,2048,1536,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
        char file[128];
        snprintf(file,sizeof(file),"/var/tmp/thug2-box-%d.ppm",boxes::capture);
        boxes::capture=-1;
        if(auto* f=fopen(file,"wb")){
            int step=manualView?1:2;
            fprintf(f,"P6\n%d %d\n255\n",2048/step,1536/step);
            unsigned char row[2048*3];
            for(int y=1535;y>=0;y-=step){
                for(int x=0;x<2048/step;x++)
                    memcpy(row+x*3,rgba.data()+4*(y*2048+x*step),3);
                if(fwrite(row,3,2048/step,f)!=size_t(2048/step)) ++errors;
            }
            if(fclose(f)) ++errors;
        }else ++errors;
    }
#endif
    drawable=id;
    ++swaps;
    if (takeSample) {
        GLint kind=0, id=0;
        glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,
            GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&kind);
        if (kind==GL_TEXTURE) glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,
            GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&id);
        originalDepth=id;
        reference=sample();
        takeSample=false;
    }
}
static void replay(bool present) {
    onMain=true;
    glBindFramebuffer(GL_FRAMEBUFFER,substitute ? substitute : drawable);
    for (auto& command:tape) command();
    if (present && !SDL_GL_SwapWindow(sys::sdl_window())) ++errors;
}
// The sampled display texture remains the original size. Scale only the
// final drawable; particle and intermediate targets retain their own sizes.
struct Target {
    GLuint fbo{}, colour{}, depth{};
    void create(int w,int h) {
        width=w; height=h;
        glGenFramebuffers(1,&fbo);
        glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        auto attach=[&](GLuint& rb,GLenum format,GLenum slot){
            glGenRenderbuffers(1,&rb);
            glBindRenderbuffer(GL_RENDERBUFFER,rb);
            glRenderbufferStorage(GL_RENDERBUFFER,format,w,h);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER,slot,GL_RENDERBUFFER,rb);
        };
        attach(colour,GL_RGBA8_OES,GL_COLOR_ATTACHMENT0);
        if (originalDepth) {
            GLint previous=0;
            glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);
            glGenTextures(1,&scaledDepth);
            glBindTexture(GL_TEXTURE_2D,scaledDepth);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT,w,h,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_SHORT,nullptr);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,scaledDepth,0);
            glBindTexture(GL_TEXTURE_2D,previous);
        } else attach(depth,GL_DEPTH_COMPONENT16,GL_DEPTH_ATTACHMENT);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) ++errors;
        substitute=fbo;
    }
    ~Target() {
        substitute=0;
        if (scaledDepth) { glDeleteTextures(1,&scaledDepth); scaledDepth=0; }
        glBindFramebuffer(GL_FRAMEBUFFER,drawable);
        if (fbo) glDeleteFramebuffers(1,&fbo);
        if (colour) glDeleteRenderbuffers(1,&colour);
        if (depth) glDeleteRenderbuffers(1,&depth);
    }
};
static void verify() {
    GLenum error=glGetError();
    if (error) { ++errors; SDL_Log("isolate GL %x",error); }
}
#ifdef IPAD_TRIPLE
static int64_t cpuMicros() {
    thread_basic_info_data_t info{};
    mach_msg_type_number_t n=THREAD_BASIC_INFO_COUNT;
    if(thread_info(pthread_mach_thread_np(pthread_self()),THREAD_BASIC_INFO,
                   reinterpret_cast<thread_info_t>(&info),&n)!=KERN_SUCCESS) {
        ++errors;
        return 0;
    }
    return (int64_t(info.user_time.seconds)+info.system_time.seconds)*1000000
           +info.user_time.microseconds+info.system_time.microseconds;
}

// All three paths use the same frozen simulation tick and warmed resources.
// Rotate order across visits. A drain belongs to the entire batch, not each draw.
static void triple(void (*render)(),unsigned baseline) {
    constexpr unsigned count=32;
    constexpr const char* labels[]={"prepare","replay","normal"};
    for(unsigned group=0;group<2 && !errors;++group) {
        noSwap=group==1;
        for(unsigned j=0;j<3 && !errors;++j) {
            unsigned path=(j+leg/2)%3;
            if(path==0 && !noSwap) continue;
            auto run=[&]{
                if(path==1) replay(!noSwap);
                else render();
            };
            dry=path==0;
            for(int i=0;i<3;i++) run();
            glFinish();
            verify();
            draws=swaps=0;
            auto cpu=cpuMicros();
            auto start=SDL_GetTicksNS();
            for(unsigned i=0;i<count;i++) run();
            auto submit=SDL_GetTicksNS();
            if(!dry) glFinish();
            auto end=SDL_GetTicksNS();
            auto consumed=cpuMicros()-cpu;
            dry=false;
            verify();
            if(path!=1 && (swaps!=count || draws!=baseline*count)) ++errors;
            SDL_Log("triple %u %s %s present=%u frames=%u draws=%u ms=%.4f cpu=%.4f drain=%.4f errors=%u",
                    leg,name,labels[path],unsigned(!noSwap),count,path==1?baseline*count:draws,
                    (end-start)*1e-6/count,consumed*.001/count,(end-submit)*1e-6/count,errors);
            render::glstate::reset();
        }
    }
}
#endif
#ifdef IPAD_FAR
static void farTest(void (*render)(),unsigned baseline) {
    ++far::generation;
    far::scan=true;
    render();
    far::scan=false;
    noSwap=false;
    auto sampleGroup=[&](unsigned group) {
        far::omit=group;
        render::mobile_range::requested=render::mobile_range::metres=group==far::range ? 60 : 0;
        for(int i=0;i<3;i++)render();
        glFinish();
        verify();
        constexpr unsigned count=24;
        draws=swaps=far::skipped=0;
        auto cpu=cpuMicros();
        auto start=SDL_GetTicksNS();
        for(unsigned i=0;i<count;i++) render();
        auto submit=SDL_GetTicksNS();
        glFinish();
        auto end=SDL_GetTicksNS();
        auto used=cpuMicros()-cpu;
        verify();
        if(swaps!=count || !draws || (!group && draws!=count*baseline)) ++errors;
        SDL_Log("far test %u %s %u %u %u %u %.4f %.4f %.4f %u",far::generation,name,group,
            count,draws,far::skipped,(end-start)*1e-6/count,used*.001/count,(end-submit)*1e-6/count,errors);
    };
    sampleGroup(0);
    constexpr unsigned groups[]={1,2,3,4,5,6,7,8,9,11,12,13,14,15};
    for(unsigned j=0;j<std::size(groups);j++)
        sampleGroup(groups[(j+(leg/2)*5)%std::size(groups)]);
    sampleGroup(0);
    // The global switch also changes particle and instance culling. Run it last.
    sampleGroup(far::range);
    render::mobile_range::requested=render::mobile_range::metres=0;
    far::omit=0;
}
#endif
#ifdef IPAD_BOXES
static void boxTest(void (*render)(),unsigned baseline) {
    ++far::generation;
    boxes::sectors.clear();
#ifdef IPAD_FACADES
    if(!boxes::load()){++errors;return;}
    relief::begin();
#endif
    far::scan=true;
    render();
    far::scan=false;
    boxes::build();
#ifdef IPAD_FACADES
    if(relief::resident::enabled){
        relief::resident::prepare();
        boxes::indices=relief::resident::frame;
        if(boxes::indices.size()!=relief::elements.size()){++errors;return;}
    }else if(relief::qem){
        boxes::vertices.clear();
        boxes::coords.clear();
        boxes::indices.clear();
        for(auto r:relief::visible){
            if(boxes::vertices.size()+r.count>65536){++errors;return;}
            for(unsigned i=0;i<r.count;i++){
                auto& v=relief::alternatePool[r.first+i];
                boxes::indices.push_back(uint16_t(boxes::vertices.size()));
                boxes::vertices.push_back(v.xyz);
                boxes::coords.push_back(v.uv);
            }
        }
    }
    if(relief::enabled)
        SDL_Log("relief scene %u %u %u %u %u %u %u",far::generation,
                relief::used[0],relief::used[1],relief::used[2],relief::fallback,
                unsigned(relief::elements.size()/3),unsigned(boxes::indices.size()/3));
#endif
    SDL_Log("box scene %u %s %u %u",far::generation,name,unsigned(boxes::sectors.size()),baseline);
    auto select=[](unsigned path){
        far::omit=path ? far::buildings : 0;
#ifdef IPAD_FACADES
        boxes::active=path!=0;
        boxes::textured=path==2 || (boxes::hazeTest && path==1);
        boxes::haze=boxes::hazeTest && (path==2 || (relief::enabled && path==1));
        relief::resident::active=relief::resident::enabled && path==2;
        const bool detail=relief::enabled && path==(relief::qem ? 1 : 2);
        if(detail!=relief::selected){
            boxes::vertices.swap(relief::positions);
            boxes::coords.swap(relief::uv);
            boxes::indices.swap(relief::elements);
            relief::selected=detail;
        }
#else
        boxes::active=path==1;
#endif
    };
    noSwap=false;
    // Balanced ordering, opposite on the second sweep of each snapshot.
    for(unsigned j=0;j<6;j++){
        unsigned path=(leg/2+(j<3?j:5-j))%3;
        select(path);
        for(unsigned i=0;i<4;i++)render();
        glFinish();
        verify();
        constexpr unsigned count=32;
        draws=swaps=far::skipped=boxes::calls=0;
        auto cpu=cpuMicros();
        auto start=SDL_GetTicksNS();
        for(unsigned i=0;i<count;i++)render();
        auto submit=SDL_GetTicksNS();
        glFinish();
        auto end=SDL_GetTicksNS();
        auto used=cpuMicros()-cpu;
        verify();
        if(swaps!=count || !draws || boxes::calls!=(boxes::active?count:0) ||
           (!path && draws!=count*baseline)) ++errors;
        SDL_Log("box test %u %u %u %u %u %u %.4f %.4f %.4f %u",far::generation,path,count,
            draws,far::skipped,boxes::calls,(end-start)*1e-6/count,used*.001/count,(end-submit)*1e-6/count,errors);
    }
    noSwap=true;
    if(leg<2){
        for(int path=0;path<3;path++){
            select(path);
            boxes::capture=int(leg)*3+path;
            render();
        }
    }
    select(0);
    verify();
}
#endif
#ifdef IPAD_FACADES
#include "arch_bench.inl"
#include "material_bench.inl"
#include "cost_bench.inl"
#include "seven.inl"
#include "inventory.inl"
#endif
void measure(void (*render)()) {
#ifdef IPAD_FACADES
    if(arch::ready && inventory::requested)return inventory::run(render);
    if(arch::ready && seven::requested)return sevenBench(render);
    if(arch::ready && walk_cache::costRequested)return costBench(render);
    if(arch::ready && matprobe::requested)return materialBench(render);
    if(arch::ready)return arch::run(render);
#endif
    burst=true;
    noSwap=true;
    retained=false;
    difference=errors=bytes=0;
    verify();
    render();
    render();
    draws=swaps=0;
    takeSample=true;
    retained=mode=='C';
    if (retained) render::mobile::packet_frame(true);
    recording=mode=='B' || mode=='F';
    render();
    recording=false;
    if (retained) render::mobile::packet_end();
    const unsigned baseline=draws;
    if (!baseline || swaps!=1 || takeSample) ++errors;
    int w=0,h=0;
    glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_WIDTH,&w);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_HEIGHT,&h);
    if (w!=2048 || h!=1536) ++errors;
    GLint colour=0;
    glGetIntegerv(GL_RENDERBUFFER_BINDING,&colour);
    auto run=[&]{
        if (mode=='B' || mode=='F') {replay(!noSwap); return;}
        if (retained) render::mobile::packet_frame(false);
        render();
        if (retained) render::mobile::packet_end();
    };
    verify();
    if (!errors) {
        run();
        check();
        verify();
    }
    SDL_Log("isolate snapshot %c %u %s tick=%u draws=%u commands=%u bytes=%u pixelDiff=%u errors=%u w=%d h=%d",
            mode,leg,name,tick,baseline,unsigned(tape.size()),unsigned(bytes),difference,errors,w,h);
#ifdef IPAD_BOXES
    if(!difference && !errors) boxTest(render,baseline);
    else ++errors;
#elif defined(IPAD_FAR)
    if(!difference && !errors) farTest(render,baseline);
    else ++errors;
#elif defined(IPAD_TRIPLE)
    if(!difference && !errors) triple(render,baseline);
    else ++errors;
#else
    // Compare the same native resolution both with and without a swap.
    // The full-resolution no-swap leg reuses the actual drawable.
    for (int scale:{0,16,5,8,12}) {
        if (errors || (scale && scale!=16 && mode!='B')) break;
        noSwap=scale!=0;
        Target target;
        if (scale && scale!=16) target.create(scale*128,scale*96);
        if (errors) break;
        for (int i=0;i<3;i++) run();
        glFinish();
        verify();
        if (errors) break;
        constexpr unsigned count=32;
        draws=hits=misses=layers=skins=swaps=0;
        const auto start=SDL_GetTicksNS();
        for (unsigned i=0;i<count;i++) run();
        const auto submit=SDL_GetTicksNS();
        glFinish();
        const auto end=SDL_GetTicksNS();
        verify();
        if (mode!='B' && (swaps!=count || !draws)) ++errors;
        SDL_Log("isolate sample %c %u %s width=%u present=%u frames=%u ms=%.4f drain=%.4f draws=%u hits=%u misses=%u layers=%u skins=%u errors=%u",
                mode,leg,name,scale?scale*128:2048,unsigned(!noSwap),count,(end-start)*1e-6/count,
                (end-submit)*1e-6, mode=='B'?baseline*count:draws,hits,misses,layers,skins,errors);
    }
#endif
    glBindRenderbuffer(GL_RENDERBUFFER,colour);
    glBindFramebuffer(GL_FRAMEBUFFER,drawable);
    render::glstate::reset();
    tape.clear();
    render::mobile::packet_frame(true);
    noSwap=burst=retained=false;
    SDL_Log("isolate finish %c %u errors=%u",mode,leg,errors);
}
void tickDone(uint64_t start,uint64_t end,bool drawn) {
    if(mode=='J'){
        static unsigned startup;
        if(!phase && !leg)startup=errors;
        static uint64_t since;
        static unsigned ticks,rendered;
        if(phase<warm){
            since=end;ticks=rendered=swaps=0;
            drive::counts={};
            return;
        }
        ++ticks;
        rendered+=drawn;
        if(phase+1==length){
            auto& c=drive::counts;
            SDL_Log("drive result %u %s %u %u %u %u %.3f %u %u %u %u %u %u %u %u %u",
                    leg,name,unsigned(drive::on),ticks,rendered,swaps,(end-since)*1e-6,
                    c.passes,c.levels[0],c.levels[1],c.levels[2],c.switched,c.uploads,c.bytes,c.overflow,errors-startup);
            SDL_Log("drive validation %u startup=%u cumulative=%u",leg,startup,errors);
        }
        return;
    }
    if (mode!='A' && mode!='E') return;
    static uint64_t ns;
    static unsigned steps, pictures;
    if (phase<warm) { steps=pictures=0; ns=0; return; }
    ns+=end-start;
    ++steps;
    pictures+=drawn;
    if (phase+1==length)
        SDL_Log("isolate ticks %c %u %s steps=%u pictures=%u ms=%.4f hz=%.2f fps=%.2f",mode,leg,name,
                steps,pictures,ns*1e-6/steps,1e9*steps/ns,1e9*pictures/ns);
}
}
