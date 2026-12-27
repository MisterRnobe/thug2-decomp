#include <glslang/Public/ShaderLang.h>
#include <glslang/Public/ResourceLimits.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <cstring>
int main() {
    std::ifstream file("src/render_mobile/gles/particles.cpp");
    std::string src(std::istreambuf_iterator<char>{file},{});
    auto extract=[&](const char* key) {
        size_t pos=src.find(key);
        if (pos==std::string::npos) std::abort();
        pos=src.find("R\"(",pos)+3;
        return src.substr(pos,src.find(")\"",pos)-pos);
    };
    auto vertex=extract("constexpr auto vertex");
    auto fragment=extract("constexpr auto fragment");
    glslang::InitializeProcess();
    for(auto define:{"","MASK_PARTICLES","FULL_PARTICLES","SMALL_PARTICLES","FAST_COLOUR","ALPHA_ONLY"}){
        const bool fast=!std::strcmp(define,"FAST_COLOUR") || !std::strcmp(define,"ALPHA_ONLY");
        if(fast) {
            vertex=extract("constexpr auto fastVertex");
            fragment=extract("constexpr auto fastFragment");
        }
        std::string fs=(*define ? std::string("#define ")+define+"\n" : "")+fragment;
        glslang::TShader v(EShLangVertex), f(EShLangFragment);
        const char* vs=vertex.c_str(); const char* source=fs.c_str();
        v.setStrings(&vs,1); f.setStrings(&source,1);
        for(auto shader:{&v,&f}) if(!shader->parse(GetDefaultResources(),100,false,EShMsgDefault)){
            std::cerr<<shader->getInfoLog(); return 1;
        }
        glslang::TProgram program;
        program.addShader(&v); program.addShader(&f);
        if(!program.link(EShMsgDefault)||!program.buildReflection()){std::cerr<<program.getInfoLog();return 2;}
        bool depth=program.getUniformIndex("sceneDepth")>=0;
        bool branch=program.getUniformIndex("reduced")>=0;
        std::cout<<define<<" depth="<<depth<<" reduced="<<branch<<"\n";
        if(fast) {
            if(depth || branch || program.getUniformIndex("cutoff")<0 ||
               program.getUniformIndex("fixedAlpha")<0 || program.getUniformIndex("kind")<0 ||
               (program.getUniformIndex("factor")>=0)!=bool(std::strcmp(define,"ALPHA_ONLY")))return 4;
            continue;
        }
        if(depth!=bool(std::strcmp(define,"FULL_PARTICLES")) || branch!=(!*define || !std::strcmp(define,"MASK_PARTICLES")))return 3;
    }
    glslang::FinalizeProcess();
}
