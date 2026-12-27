// Freeze at the midpoint of a survey leg. Keep gameplay, Present and VSync
// outside the timed interval. Each row includes the final queue drain.
static void sevenBench(void (*render)()){
    using namespace seven;
    arch::ready=requested=false;
    arch::running=burst=noSwap=true;
    errors=0;
    auto old=matprobe::selected;
    GLint colour=0,w=0,h=0;
    glGetIntegerv(GL_RENDERBUFFER_BINDING,&colour);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_WIDTH,&w);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_HEIGHT,&h);
    auto draw=[&]{arch::slot=0;render();};
    draw();draw();
    takeSample=true;draw();verify();
    SDL_Log("seven start tick=%u size=%dx%d drawable=%u depth=%u",tick,w,h,drawable,originalDepth);
    if(w!=2048 || h!=1536 || takeSample)++errors;
    constexpr Mode plan[][9]={
        {base,cpu,small,flat,one,empty,skip,noWorld,base},
        {base,noWorld,skip,empty,one,flat,small,cpu,base},
        {base,one,small,noWorld,empty,flat,cpu,skip,base}};
    constexpr unsigned n=12;
    for(unsigned r=0;r<3 && !errors;r++)for(auto m:plan[r]){
        current=m;
        Target target;
        if(m==small){
            target.create(320,240);
            glBindRenderbuffer(GL_RENDERBUFFER,colour);
            onMain=true;
        }
        ::render::glstate::reset();
        matprobe::selected=m==flat?matprobe::original:matprobe::noDiscard;
        arch::test=m==flat?arch::fragmentOnly:arch::normal;
        dry=m==cpu;
        for(int i=0;i<3;i++)draw();
        glFinish();verify();
        draws=swaps=matprobe::worldCalls=matprobe::elements=scaledCalls=vertices=0;
        auto used=cpuMicros();
        auto start=SDL_GetTicksNS();
        for(unsigned i=0;i<n;++i)draw();
        auto submit=SDL_GetTicksNS();
        if(!dry)glFinish();
        auto end=SDL_GetTicksNS();
        used=cpuMicros()-used;
        dry=false;
        verify();
        if(!draws || swaps!=n || (m==noWorld && matprobe::worldCalls))++errors;
        SDL_Log("seven block %u %u %.4f %.4f %.4f %u %u %u %u %u %u",r,unsigned(m),
          (end-start)*1.e-6/n,used*.001/n,(end-submit)*1.e-6/n,draws/n,
          matprobe::worldCalls/n,matprobe::elements/n,vertices/n,scaledCalls/n,errors);
        if(errors)break;
    }
    matprobe::selected=old;
    current=base;arch::test=arch::normal;
    arch::running=burst=noSwap=dry=false;
    ::render::glstate::reset();
    SDL_Log("seven done %u",errors);
}
