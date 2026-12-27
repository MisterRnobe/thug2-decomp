// Fixed simulation tick, no presentation. Drain once per measured batch.
void arch::run(void (*render)()){
    ready=false;
    running=burst=noSwap=true;
    errors=0;
    GLint target=0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING,&target);
    GLint w=0,h=0;
    glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_WIDTH,&w);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_HEIGHT,&h);
    SDL_Log("arch start %s tick=%u size=%dx%d",berlinView?"BE":"BO",tick,w,h);
    if(w!=2048 || h!=1536)++errors;
    constexpr int n=16;
    constexpr Test plan[][10]={
        {normal,flatAll,flatOpaque,merged,solidDecals,sortedOpaque,fragmentOnly,solidStatic,lateOnly,normal},
        {normal,lateOnly,solidStatic,fragmentOnly,sortedOpaque,solidDecals,merged,flatOpaque,flatAll,normal},
        {normal,solidDecals,fragmentOnly,flatOpaque,merged,solidStatic,sortedOpaque,lateOnly,flatAll,normal}};
    auto draw=[&]{slot=0; render();};
    Pixels separate{};
    bool hadSeparate=false;
    for(unsigned r=0;r<3 && !errors;r++)for(auto t:plan[r]){
        test=t;
        for(int i=0;i<3;i++)draw();
        glFinish();
        verify();
        if(t==flatOpaque || t==merged){
            auto pixels=sample();
            if(t==flatOpaque){separate=pixels;hadSeparate=true;}
            else if(hadSeparate)SDL_Log("arch pair sample_equal=%u",unsigned(separate==pixels));
        }
        blended=solidCalls=draws=swaps=pieces=drawsFlat=tris=promoted=reordered=0;
        auto cpu=cpuMicros();
        auto start=SDL_GetTicksNS();
        for(int i=0;i<n;i++)draw();
        auto submit=SDL_GetTicksNS();
        glFinish();
        auto end=SDL_GetTicksNS();
        auto used=cpuMicros()-cpu;
        verify();
        if(!draws || swaps!=n)++errors;
        SDL_Log("arch block round=%u test=%u frames=%u ms=%.4f cpu=%.4f drain=%.4f draws=%u meshes=%u flatCalls=%u triangles=%u promoted=%u solidCalls=%u sorted=%u blend=%u errors=%u",
          r,unsigned(t),n,(end-start)*1.e-6/n,used*.001/n,(end-submit)*1.e-6/n,draws/n,pieces/n,drawsFlat/n,tris/n,promoted/n,solidCalls/n,reordered/n,blended/n,errors);
        if(errors)break;
    }
    test=normal;
    if(cleanup)cleanup();
    glBindFramebuffer(GL_FRAMEBUFFER,target);
    render::glstate::reset();
    running=burst=noSwap=armed=false;
    SDL_Log("arch complete errors=%u",errors);
}
