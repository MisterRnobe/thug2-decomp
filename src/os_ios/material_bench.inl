// One simulation tick. Alternate order, bracket each group with original.
// Compilation, half-size texture creation and readbacks stay outside timing.
static void materialBench(void (*render)()){
    using namespace matprobe;
    arch::ready=false;
    arch::running=burst=noSwap=true;
    errors=0;
    GLint target=0,w=0,h=0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING,&target);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_WIDTH,&w);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_HEIGHT,&h);
    SDL_Log("mat start %s tick=%u size=%dx%d",berlinView?"BE":"BO",tick,w,h);
    if(w!=2048 || h!=1536)++errors;
    constexpr int n=16;
    constexpr Mode plan[][8]={
        {original,colour,matprobe::texture,modulate,base,half,noDiscard,original},
        {original,noDiscard,half,base,modulate,matprobe::texture,colour,original},
        {original,base,colour,half,matprobe::texture,noDiscard,modulate,original},
        {original,modulate,noDiscard,matprobe::texture,half,colour,base,original}};
    auto draw=[&]{arch::slot=0;render();};
    unsigned refDraws=0,refElements=0,refWorld=0;
    Pixels pixels{};
    for(unsigned r=0;r<4 && !errors;r++)for(Mode t:plan[r]){
        selected=t;
        for(int i=0;i<4;i++)draw();
        glFinish();
        verify();
        auto shot=sample();
        if(!refDraws)pixels=shot;
        unsigned diff=0;
        for(size_t j=0;j<shot.size();j+=4)
            if(std::memcmp(&pixels[j],&shot[j],3))++diff;
        arch::blended=draws=swaps=worldCalls=matprobe::elements=multi=cutoffs=halfBinds=fullBinds=0;
        auto initialPrograms=compiled,initialCopies=created;
        auto cpu=cpuMicros();
        auto start=SDL_GetTicksNS();
        for(int i=0;i<n;i++)draw();
        auto submit=SDL_GetTicksNS();
        glFinish();
        auto end=SDL_GetTicksNS();
        auto used=cpuMicros()-cpu;
        verify();
        if(!refDraws){refDraws=draws;refElements=matprobe::elements;refWorld=worldCalls;}
        if((t==noDiscard && cutoffs) || !draws || !worldCalls || swaps!=n || initialPrograms!=compiled || initialCopies!=created ||
           (t==half && !halfBinds))++errors;
        SDL_Log("mat block round=%u test=%u frames=%u ms=%.4f cpu=%.4f drain=%.4f draws=%u world=%u elements=%u multi=%u cutoff=%u blend=%u small=%u fallback=%u programs=%u copies=%u diff=%u same=%u errors=%u",
          r,unsigned(t),n,(end-start)*1.e-6/n,used*.001/n,(end-submit)*1.e-6/n,draws/n,worldCalls/n,matprobe::elements/n,multi/n,cutoffs/n,arch::blended/n,halfBinds/n,fullBinds/n,compiled,created,diff,
          unsigned(draws==refDraws && matprobe::elements==refElements && worldCalls==refWorld),errors);
        if(errors)break;
    }
    // Check full-frame RGB after the timed series. Compare a repeat of
    // the original too, so any renderer drift is visible in the log.
    if(!errors){
        std::vector<unsigned char> originalFrame(4*w*h),current(4*w*h);
        auto read=[&](Mode mode,auto& dst){
            selected=mode;
            draw();draw();
            glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,dst.data());
            verify();
        };
        read(original,originalFrame);
        for(Mode mode:{colour,matprobe::texture,modulate,base,half,noDiscard,original}){
            read(mode,current);
            unsigned changed=0,noticeable=0,large=0;
            uint64_t total=0;
            for(size_t i=0;i<current.size();i+=4){
                int peak=0;
                for(unsigned j=0;j<3;j++){
                    int delta=std::abs(int(current[i+j])-originalFrame[i+j]);
                    total+=delta;peak=std::max(peak,delta);
                }
                changed+=peak>0;noticeable+=peak>4;large+=peak>32;
            }
            SDL_Log("mat pixels test=%u changed=%u over4=%u over32=%u mae=%.6f",unsigned(mode),
                    changed,noticeable,large,double(total)/(3*w*h));
        }
    }
    selected=active=off;
    if(releaseCopies)releaseCopies();
    glBindFramebuffer(GL_FRAMEBUFFER,target);
    render::glstate::reset();
    arch::running=burst=noSwap=arch::armed=requested=false;
    verify();
    SDL_Log("mat complete errors=%u textures=%u from=%u to=%u",errors,created,oldPixels,newPixels);
}
