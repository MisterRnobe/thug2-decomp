#include "render_mobile/gles/hud.h"
#include <glslang/Public/ShaderLang.h>
#include <glslang/Public/ResourceLimits.h>
#include <iostream>

using namespace render::gles;

static bool check(const char* vs, const char* fs, bool texture, bool cutoff, bool generic=false)
{
    glslang::TShader vert(EShLangVertex), frag(EShLangFragment);
    vert.setStrings(&vs,1);
    frag.setStrings(&fs,1);
    for (auto* s : {&vert,&frag}) {
        if (!s->parse(GetDefaultResources(),100,false,EShMsgDefault)) {
            std::cerr << s->getInfoLog();
            return false;
        }
    }
    glslang::TProgram program;
    program.addShader(&vert);
    program.addShader(&frag);
    if (!program.link(EShMsgDefault) || !program.buildReflection()) {
        std::cerr << program.getInfoLog();
        return false;
    }
    auto active=[&](const char* key){ return program.getUniformIndex(key)>=0; };
    return active("viewport") && active("image")==texture && active("cutoff")==cutoff &&
           active("textured")==generic && active("offscreen")== (vs==hudVertex);
}

int main()
{
    glslang::InitializeProcess();
    const bool ok=check(hudVertex,hudFragment,true,true,true) &&
                  check(hudVertex,hudTextureFragment,true,false) &&
                  check(hudVertex,hudMaskFragment,true,true) &&
                  check(hudVertex,hudSolidFragment,false,false) &&
                  check(controlsVertex,controlsFragment,true,false);
    glslang::FinalizeProcess();
    return ok ? 0 : 1;
}
