// Frozen harbor view. Flush after each timed batch, never between its frames.
static void costBench(void (*render)()) {
    namespace wc = walk_cache;
    namespace range = ::render::mobile_range;
    const auto oldRange = range::metres;
    const auto oldLod = drive::on;
    const auto oldMaterial = matprobe::selected;
    arch::ready = false;
    arch::running = burst = noSwap = true;
    errors = 0;
    GLint w=0,h=0;
    glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_WIDTH,&w);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_HEIGHT,&h);
    SDL_Log("cost start %dx%d tick=%u",w,h,tick);
    enum Test { normal, particles, late, shadows, far60, far35, fullBuildings, both,
                distant, near, bias, nonBias, blend, distant80, distant100 };
    constexpr Test plan[][9] = {
        {normal,particles,late,shadows,far60,far35,fullBuildings,both,normal},
        {normal,near,distant,bias,nonBias,blend,distant80,distant100,normal},
        {normal,both,fullBuildings,far35,far60,shadows,late,particles,normal},
        {normal,distant100,distant80,blend,nonBias,bias,distant,near,normal},
        {normal,shadows,far35,late,fullBuildings,particles,both,far60,normal},
        {normal,bias,distant80,near,distant100,distant,nonBias,blend,normal},
        {normal,far60,both,particles,fullBuildings,late,far35,shadows,normal},
        {normal,blend,nonBias,distant,distant100,near,distant80,bias,normal}};
    constexpr wc::Probe probes[] = {
        wc::control,wc::control,wc::lateOff,wc::shadowsOff,wc::control,wc::control,wc::control,wc::lateOff,
        wc::farLate,wc::nearLate,wc::lateBias,wc::lateNonBias,wc::lateBlend,wc::late80,wc::late100};
    auto draw = [&]{ arch::slot=0; render(); };
    matprobe::selected=matprobe::noDiscard;
    const bool detail=std::ifstream(std::string(SDL_GetBasePath())+"BO.costdetail").good();
    const bool hospital=wc::hospitalView>=0;
    const bool oldLate=::render::mobile::lateWorld;
    constexpr Test street[]={normal,far60,particles,shadows,far35,late,normal};
    for(unsigned r=hospital?0:(detail?1:0);r<std::size(plan) && !errors;r+=hospital?1:2)
    for(unsigned k=0;k<(hospital?std::size(street):std::size(plan[0]));++k){
        Test t=hospital?street[k]:plan[r][k];
        if(hospital){
            wc::hospitalView=int(r);
            ::render::mobile::lateWorld=t==late;
        }
        wc::hideParticles = t==particles || t==both;
        wc::probe = hospital && t==late ? wc::control : probes[t];
        range::requested = range::metres = t==far60 ? 60 : t==far35 ? 35 : 0;
        drive::on=t!=fullBuildings;
        ++drive::epoch;
        for(int i=0;i<(hospital?2:4);i++)draw();
        glFinish();
        verify();
        const unsigned n=hospital?10:16;
        draws=swaps=matprobe::worldCalls=matprobe::elements=0;
        drive::counts={};
        auto cpu=cpuMicros();
        auto start=SDL_GetTicksNS();
        for(unsigned i=0;i<n;++i)draw();
        glFinish();
        auto end=SDL_GetTicksNS();
        auto used=cpuMicros()-cpu;
        verify();
        if(!draws || swaps!=n || drive::counts.overflow) ++errors;
        auto& l=drive::counts.levels;
        SDL_Log("cost round=%u test=%u ms=%.4f cpu=%.4f calls=%u world=%u elements=%u lod=%u errors=%u",
            r,unsigned(t),(end-start)*1.e-6/n,used*.001/n,draws/n,matprobe::worldCalls/n,
            matprobe::elements/n,(l[0]+l[1]+l[2])/n,errors);
        if(errors)break;
    }
    ::render::mobile::lateWorld=oldLate;
    if(hospital)wc::hospitalView=0;
    wc::hideParticles=wc::costRequested=false;
    wc::probe=wc::control;
    range::requested=range::metres=oldRange;
    drive::on=oldLod;
    ++drive::epoch;
    matprobe::selected=oldMaterial;
    arch::running=burst=noSwap=arch::armed=false;
    ::render::glstate::reset();
    SDL_Log("cost done errors=%u",errors);
}
