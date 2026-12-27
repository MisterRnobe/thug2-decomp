// Measure ownership of the opaque world buffer separately from frame timing.
// Afterwards use ordinary shaders and batching to test the zero-pixel set.
namespace inventory {
constexpr unsigned count=2048*1536;
using Image=std::vector<unsigned char>;
static Image pixels(){
    Image v(count*4);
    glReadPixels(0,0,2048,1536,GL_RGBA,GL_UNSIGNED_BYTE,v.data());
    return v;
}
static GLboolean dither;
void start(unsigned n){
    items.assign(n+1,{});
    current=0;
    dither=glIsEnabled(GL_DITHER);
    glDisable(GL_DITHER);
    GLfloat clear[4];glGetFloatv(GL_COLOR_CLEAR_VALUE,clear);
    glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);
    glClearColor(clear[0],clear[1],clear[2],clear[3]);
}
void tag(){
    auto& item=items[current];
    ++item.draws;
    GLint program=0;
    glGetIntegerv(GL_CURRENT_PROGRAM,&program);
    auto loc=glGetUniformLocation(program,"meshTag");
    if(loc<0){++item.missing;return;}
    glDisable(GL_BLEND);
    glUniform3f(loc,(current&255)/255.f,(current>>8)/255.f,173.f/255.f);
}
void read(){
    current=0;
    auto image=pixels();
    if(dither)glEnable(GL_DITHER);
    ::render::glstate::reset();
    unsigned other=0,painted=0;
    for(unsigned i=0;i<image.size();i+=4){
        unsigned k=image[i]+256*image[i+1];
        if(image[i+2]==173 && k && k<items.size()){++items[k].pixels;++painted;}
        else if(k || image[i+2])++other;
    }
    SDL_Log("inventory coverage %u %u",painted,other);
}
static void compare(const char* label,const Image& a,const Image& b){
    unsigned any=0,strong=0;
    for(unsigned i=0;i<a.size();i+=4){
        int d=0;
        for(int j=0;j<3;j++)d=std::max(d,std::abs(int(a[i+j])-b[i+j]));
        any+=d>0;strong+=d>8;
    }
    SDL_Log("inventory diff %s %u %u",label,any,strong);
}
static void run(void (*render)()){
    requested=arch::ready=false;
    arch::running=burst=noSwap=true;
    errors=0;
    auto old=matprobe::selected;
    auto draw=[&]{arch::slot=0;render();};
    // Focus routes keep the optimized queue for both the ID and timed passes.
    const bool focus=atlas::active && atlas::enabled;
    if(atlas::active && !focus){
        arch::test=arch::normal;
        matprobe::selected=matprobe::noDiscard;
        auto grab=[&](bool on){atlas::enabled=on;draw();draw();return pixels();};
        auto ref=grab(false);
        compare("repeat",ref,grab(false));
        atlas::passes=atlas::hits=atlas::directional=0;
        compare("omit",ref,grab(true));
        compare("restore",ref,grab(false));
        verify();
        SDL_Log("atlas check %u %u %u %u",atlas::passes,atlas::hits,atlas::directional,errors);
        arch::running=burst=noSwap=false;
        matprobe::selected=old;
        ::render::glstate::reset();
        return;
    }
    if(focus){
        matprobe::selected=matprobe::noDiscard;
        arch::test=arch::normal;
        draw();draw();
        draws=0;
        profilePasses=true;
        draw();
        profilePasses=false;
        SDL_Log("focus total %u",draws);
    }
    matprobe::selected=matprobe::original;
    arch::test=arch::fragmentOnly;
    explain=SDL_GetBasePath() && std::ifstream(std::string(SDL_GetBasePath())+"why.route").good();
    beginCoverage();
    ids=true;draw();ids=false;
    finishCoverage();
    verify();
    arch::test=arch::normal;
    matprobe::selected=matprobe::noDiscard;
    for(unsigned k=1;k<items.size();k++){
        const auto& m=items[k];
        if(m.queued)SDL_Log("owners %u %u %u %u",k,m.draws,m.missing,m.pixels);
    }
    if(explain){
        explain=arch::running=burst=noSwap=false;
        matprobe::selected=old;
        ::render::glstate::reset();
        SDL_Log("inventory done %u",errors);
        return;
    }
    auto capture=[&](bool cut){
        if(soc::ready)soc::enabled=cut;
        omit=cut;
        draw();draw();
        return pixels();
    };
    island::cube::attempts=island::cube::hits=island::cube::removed=0;
    auto ref=capture(false);
    compare("repeat",ref,capture(false));
    compare("omit",ref,capture(true));
    compare("restore",ref,capture(false));
    if(island::cube::active)SDL_Log("cube frozen %u %u %u",island::cube::attempts,island::cube::hits,island::cube::removed);
    verify();
    constexpr unsigned plan[]={0,1,2,3,3,2,1,0};
    for(unsigned r=0;r<(focus?8u:4u);++r){
        omit=focus ? plan[r]==1 : (r==1 || r==2);
        if(focus){
            staticLimit=plan[r]==2?60:0;
            hideTraffic=plan[r]==3;
        }
        if(soc::ready)soc::enabled=omit;
        for(int j=0;j<3;j++)draw();
        glFinish();
        draws=swaps=matprobe::worldCalls=matprobe::elements=0;
        constexpr unsigned n=12;
        auto cpu=cpuMicros();
        auto start=SDL_GetTicksNS();
        for(unsigned j=0;j<n;j++)draw();
        glFinish();
        auto elapsed=SDL_GetTicksNS()-start;
        if(focus)SDL_Log("focus timing %u %.3f %.3f %u %u %u %u %u",plan[r],elapsed*1e-6/n,
            (cpuMicros()-cpu)*.001/n,draws/n,matprobe::worldCalls/n,matprobe::elements/n,atlas::hits,atlas::passes);
        verify();
        SDL_Log("inventory timing %u %.3f %u %u %u",unsigned(omit),elapsed*1e-6/n,draws/n,
            matprobe::worldCalls/n,matprobe::elements/n);
    }
    if(focus){staticLimit=0;hideTraffic=false;}
    if(soc::ready)soc::enabled=false;
    omit=arch::running=burst=noSwap=false;
    matprobe::selected=old;
    ::render::glstate::reset();
    SDL_Log("inventory done %u",errors);
}
}
