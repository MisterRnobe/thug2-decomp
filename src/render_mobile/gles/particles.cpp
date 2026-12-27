#ifdef IPAD_WATER_SNAPSHOT
#include "render_mobile/water_snapshot.h"
#endif
#include "transform.h"
#include "particles.h"
#include "particle_probe.h"
#include <string>
#ifdef IPAD_GPU_PROFILE
#include "jump_trace.h"
#endif
#include "render_mobile/world.h"
#include "render_mobile/particle_renderer.h"
#include "render_mobile/particle_groups.h"
#include "engine/sys/stopwatch.h"
#include <SDL3/SDL.h>
#include <algorithm>

#include "wait_trace.h"
#include "state_commands.h"

namespace render::gles {
GLuint compile_shader(GLenum type, const char* source);
namespace particles {
namespace {
struct Program {
    GLuint program{};
    GLint clip{}, factor{}, fixedAlpha{}, kind{}, cutoff{}, inverse{}, unlit{}, reduced{}, flip{};
    void locate()
    {
        glstate::useProgram(program);
        auto loc = [&](const char* name) { return glGetUniformLocation(program, name); };
        const auto depth = loc("sceneDepth");
        if (depth >= 0) glUniform1i(depth, 1);
        clip = loc("clip");
        factor = loc("factor");
        fixedAlpha = loc("fixedAlpha");
        kind = loc("kind");
        cutoff = loc("cutoff");
        flip = loc("flip");
        reduced = loc("reduced");
        inverse = loc("inverseSize");
        unlit = loc("unlit");
    }
};
struct Layer {
    Program unified, colour, alpha;
#ifdef IPAD_MIST_COMPARE
    Program vent;
#endif
#ifdef IPAD_PARTICLE_COMPARE
    Program full, small;
#endif
    GLuint resolve{}, texture{}, fbo{};
    unsigned width{}, height{};
    Image* target{};
    bool failed{};
};
Layer layer;
struct AtlasTexture {
    GLuint id{};
    bool failed{};

    bool load(const char* pixels, GLenum format, unsigned w, unsigned h, const char* name)
    {
        if (id) return true;
        if (failed) return false;
        glGenTextures(1,&id);
        if (id) {
            glstate::activeTexture(GL_TEXTURE0);
            glstate::bindTexture(GL_TEXTURE_2D,id);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D,0,format,w,h,0,format,GL_UNSIGNED_BYTE,pixels);
            if (glGetError()==GL_NO_ERROR) {
                SDL_Log("%s atlas ready %ux%u",name,w,h);
                return true;
            }
            glstate::deleteTextures(1,&id);
            id=0;
        }
        SDL_Log("%s atlas unavailable, using original image",name);
        failed=true;
        return false;
    }

    void reset()
    {
        if (id) glstate::deleteTextures(1,&id);
        id=0;
        failed=false;
    }
};
AtlasTexture sprayAtlas, effectAtlas, groupAtlas;
#ifdef IPAD_EFFECT_ATLAS
using mobile_particles::EffectClip;
using mobile_particles::PlumeRule;
#include "effect_atlas.inc"
static_assert(sizeof(groupPixels)==1024*groupHeight*4+1);
#endif

mobile_particles::GroupClip loadGroup(uint32_t texture)
{
#ifdef IPAD_EFFECT_ATLAS
    if (texture) {
        for (unsigned i=0; groupKeys[i]; ++i) {
            if (groupKeys[i]==texture && groupAtlas.load(groupPixels,GL_RGBA,1024,groupHeight,"groups"))
                return {i,groupHeight};
        }
    }
#endif
    return {};
}

bool loadSpray()
{
#ifdef IPAD_SPRAY_ATLAS
    static const char spray[] =
#include "water_atlas.inc"
    ;
    static_assert(sizeof(spray)==1024*1024*2+1);
    return sprayAtlas.load(spray,GL_LUMINANCE_ALPHA,1024,1024,"spray");
#else
    return false;
#endif
}

mobile_particles::PlumeRule loadPlume(uint32_t label, uint32_t texture)
{
#ifdef IPAD_EFFECT_ATLAS
    if (!texture || !label) return {};
    auto it=std::lower_bound(std::begin(plumeRules),std::end(plumeRules),label,
        [](const PlumeRule& p,uint32_t key){ return p.label<key; });
    for (;it!=std::end(plumeRules) && it->label==label;++it) {
        if (it->clip.texture==texture &&
            effectAtlas.load(effectPixels,GL_RGBA,512,32*mobile_particles::effectRows,"effects"))
            return *it;
    }
#endif
    return {};
}

mobile_particles::EffectClip loadEffect(uint32_t texture)
{
#ifdef IPAD_EFFECT_ATLAS
    static_assert(sizeof(effectPixels)==512*32*mobile_particles::effectRows*4+1);
    for (auto clip : effectClips) {
        if (clip.texture && clip.texture==texture && effectAtlas.load(effectPixels,GL_RGBA,512,32*mobile_particles::effectRows,"effects")) {
#ifdef IPAD_WORLD_PROFILE
            static unsigned seen{};
            if (!(seen & (1u<<clip.row))) {
                seen |= 1u<<clip.row;
                SDL_Log("effect clip %08x row=%u fps=%u",texture,clip.row,clip.fps);
            }
#endif
            return clip;
        }
    }
#endif
    return {};
}
bool unavailable{};
GLuint link(const char* vs, const char* fs)
{
    auto v = compile_shader(GL_VERTEX_SHADER, vs), f = compile_shader(GL_FRAGMENT_SHADER, fs);
    GLuint id = 0;
    if (v && f) {
        id = glCreateProgram();
        glAttachShader(id, v);
        glAttachShader(id, f);
        glBindAttribLocation(id, 0, "position");
        glBindAttribLocation(id, 1, "colour");
        glBindAttribLocation(id, 2, "uv");
        glLinkProgram(id);
        GLint ok = 0;
        glGetProgramiv(id, GL_LINK_STATUS, &ok);
        if (!ok) {
            glstate::deleteProgram(id);
            id = 0;
        }
    }
    if (v)
        glDeleteShader(v);
    if (f)
        glDeleteShader(f);
    return id;
}
bool prepare(unsigned width, unsigned height)
{
    auto& l = layer;
    if (l.failed)
        return false;
    if (!l.unified.program) {
        constexpr auto vertex = R"(
            attribute vec3 position;
            attribute vec4 colour;
            attribute vec2 uv;
            uniform mat4 clip;
            uniform float flip;
            varying lowp vec4 diffuse;
            varying mediump vec2 coord;
            void main(){
                vec4 p=clip*vec4(position,1.0);
                p.y*=flip;
                p.z=2.0*p.z-p.w;
                gl_Position=p;
                diffuse=colour.bgra;
                coord=uv;
            })";
        constexpr auto fragment = R"(
            precision mediump float;
            varying lowp vec4 diffuse;
            varying mediump vec2 coord;
            uniform sampler2D image;
#ifndef FULL_PARTICLES
            uniform highp sampler2D sceneDepth;
            uniform highp vec2 inverseSize;
#endif
            uniform vec3 factor;
            uniform float fixedAlpha,cutoff;
            uniform int kind;
            uniform bool unlit;
#if !defined(FULL_PARTICLES) && !defined(SMALL_PARTICLES)
            uniform bool reduced;
#endif
            void main(){
#if !defined(MASK_PARTICLES) && !defined(FULL_PARTICLES)
#ifndef SMALL_PARTICLES
                if(reduced)
#endif
                {
                    highp float z=texture2D(sceneDepth,gl_FragCoord.xy*inverseSize).r;
                    if(gl_FragCoord.z>z+0.000008) discard;
                }
#endif
                vec4 t=texture2D(image,coord);
                float a=2.0*t.a*((kind==5 || kind==6)?fixedAlpha:diffuse.a);
#ifndef MASK_PARTICLES
                if(a<cutoff) discard;
                const bool visible=true;
#else
                bool visible=a>=cutoff;
                if(reduced) {
                    highp float z=texture2D(sceneDepth,gl_FragCoord.xy*inverseSize).r;
                    visible=visible && gl_FragCoord.z<=z+0.000008;
                }
#endif
                vec3 rgb=unlit?vec3(0.5):diffuse.rgb;
                vec4 source=(kind==4 || kind==5)?vec4(a):vec4(4.0*t.rgb*rgb*factor,a);
                // All supported blends preserve the destination for a zero source.
                // Particle draws never write depth.
                gl_FragColor=visible?source:vec4(0.0);
            })";
#ifdef IPAD_GPU_PROFILE
        if (trace::probe == trace::Probe::maskParticles)
            l.unified.program = link(vertex, (std::string("#define MASK_PARTICLES\n") + fragment).c_str());
        else
#endif
            l.unified.program = link(vertex, fragment);
        l.resolve = link(R"(
            attribute vec2 position;
            varying mediump vec2 coord;
            void main(){coord=position*0.5+0.5;gl_Position=vec4(position,0.0,1.0);}
        )",
                         R"(
            precision mediump float;
            varying mediump vec2 coord;
            uniform sampler2D image;
            void main(){gl_FragColor=texture2D(image,coord);}
        )");
        if (!l.unified.program || !l.resolve) {
            l.failed = true;
            SDL_Log("particle layer: shader unavailable");
            return false;
        }
        l.unified.locate();
        // Full resolution already has hardware depth. Resolve material flags once
        // per vertex. A masked zero contributes nothing for either accepted blend.
        constexpr auto fastVertex = R"(
            attribute vec3 position;
            attribute vec4 colour;
            attribute vec2 uv;
            uniform mat4 clip;
            uniform float flip, fixedAlpha;
            uniform bool unlit;
            uniform int kind;
            varying mediump vec4 tint;
            varying mediump vec2 coord;
            void main(){
                vec4 p=clip*vec4(position,1.0);
                p.y*=flip;
                p.z=2.0*p.z-p.w;
                gl_Position=p;
                tint=vec4(unlit?vec3(0.5):colour.bgr,
                          (kind==5 || kind==6)?fixedAlpha:colour.a);
                coord=uv;
            })";
        constexpr auto fastFragment = R"(
            precision mediump float;
            varying mediump vec4 tint;
            varying mediump vec2 coord;
            uniform sampler2D image;
            uniform vec3 factor;
            uniform float cutoff;
            void main(){
                lowp vec4 t=texture2D(image,coord);
                float a=2.0*t.a*tint.a;
#ifdef ALPHA_ONLY
                vec4 source=vec4(a);
#else
                vec4 source=vec4(4.0*t.rgb*tint.rgb*factor,a);
#endif
                gl_FragColor=source*step(cutoff,a);
            })";
        l.colour.program=link(fastVertex,fastFragment);
        l.alpha.program=link(fastVertex,(std::string("#define ALPHA_ONLY\n")+fastFragment).c_str());
        for (auto* fast : {&l.colour,&l.alpha}) {
            if (fast->program) fast->locate();
            else SDL_Log("particle specialization unavailable, using unified shader");
        }
#ifdef IPAD_MIST_COMPARE
        l.vent.program = link(vertex,R"(
            precision mediump float;
            varying lowp vec4 diffuse;
            varying mediump vec2 coord;
            uniform sampler2D image;
            uniform vec3 factor;
            void main(){
                lowp vec4 t=texture2D(image,coord);
                gl_FragColor=t*diffuse*vec4(4.0*factor,2.0);
            })");
        if (!l.vent.program) return false;
        l.vent.locate();
#endif
#ifdef IPAD_PARTICLE_COMPARE
        l.full.program = link(vertex, (std::string("#define FULL_PARTICLES\n") + fragment).c_str());
        l.small.program = link(vertex, (std::string("#define SMALL_PARTICLES\n") + fragment).c_str());
        if (!l.full.program || !l.small.program) {
            SDL_Log("particle layer: shader unavailable");
            l.failed = true;
            return false;
        }
        l.full.locate();
        l.small.locate();
        if (l.full.inverse >= 0 || l.small.inverse < 0 || l.full.reduced >= 0 || l.small.reduced >= 0) {
            SDL_Log("particle layer: invalid specialized uniforms");
            l.failed = true;
            return false;
        }
#endif
        glGenTextures(1, &l.texture);
        glGenFramebuffers(1, &l.fbo);
    }
    if (!width || !height) return true;
    glstate::bindFramebuffer(GL_FRAMEBUFFER, l.fbo);
    if (l.width != width || l.height != height) {
        l.width = width;
        l.height = height;
        glstate::bindTexture(GL_TEXTURE_2D, l.texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, l.texture, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            l.failed = true;
            SDL_Log("particle layer: framebuffer unavailable");
            return false;
        }
        SDL_Log("particle layer: layer %ux%u", width, height);
    }
    return true;
}
} // namespace
bool depth_supported()
{
    static const bool supported = SDL_GL_ExtensionSupported("GL_OES_depth_texture");
    if (!supported && !unavailable) {
        SDL_Log("particle layer: depth texture unavailable");
        unavailable = true;
    }
    return supported && !unavailable;
}
bool attach_depth(Image& img, unsigned w, unsigned h)
{
    if (!img.depthTexture)
        glGenTextures(1, &img.depthTexture);
    glstate::bindTexture(GL_TEXTURE_2D, img.depthTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT, nullptr);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, img.depthTexture, 0);
    glstate::bindTexture(GL_TEXTURE_2D, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE)
        return true;
    unavailable = true;
    SDL_Log("particle layer: depth attachment unavailable");
    return false;
}
bool submit(const uint8_t* vertices, const void* indices, unsigned quads, mobile_particles::Atlas atlas)
{
    auto& s = state();
    auto& l = layer;
    const auto& b = gpu().state_block();
    using R = GpuRenderState;
    using namespace gpu_value;
    auto rs = [&](R r) { return b.render_state(r); };
    auto* tex = s.bound.textures[0];
    static unsigned reports{};
    if (reports < 12 && quads >= 16) {
        ++reports;
        SDL_Log("particle layer: quads=%u depth=%d shader=%d texture=%d blend=%u/%u/%u z=%u/%u", quads,
                int(s.target && s.target->image->depthSampled),
                s.bound.pixel ? int(s.bound.pixel->program.program) : -1, int(tex != nullptr), rs(R::kAlphaBlendEnable),
                rs(R::kSrcBlend), rs(R::kDestBlend), rs(R::kZEnable), rs(R::kZWriteEnable));
    }
    if (!tex || !s.target || !s.bound.pixel ||
        !rs(R::kAlphaBlendEnable) || rs(R::kZWriteEnable) || !rs(R::kZEnable) || l.failed)
        return false;
    auto& target = *s.target->image;
    auto vp = b.viewport;
    if (vp.width && (vp.x || vp.y || vp.width != target.desc.width || vp.height != target.desc.height))
        return false;
    auto shader = s.bound.pixel->program;
    auto kind = unsigned(shader.program);
    if (kind != 1 && kind != 4 && kind != 5 && kind != 6 && (kind != 7 || (shader.material_alpha_flags & 1)))
        return false;
    auto src = rs(R::kSrcBlend), dst = rs(R::kDestBlend);
    // Destination-dependent blends need the actual scene colour.
    if ((src != kBlendOne && src != kBlendSrcAlpha) || (dst != kBlendOne && dst != kBlendInvSrcAlpha))
        return false;
    const bool reduced = mobile_particles::divisor() > 1 && target.depthSampled && target.attachment;
    const auto& fast = (kind==4 || kind==5) ? l.alpha : l.colour;
    bool specialize = !reduced;
#ifdef IPAD_GPU_PROFILE
    if (trace::probe == trace::Probe::maskParticles) specialize=false;
#endif
#ifdef IPAD_MIST_COMPARE
    using mobile_particles::VentTest;
    const auto test = mobile_particles::ventDraw ? mobile_particles::ventTest : VentTest::normal;
    specialize = !reduced && mobile_particles::ventTest==VentTest::allShaders;
#endif
    // prepare() links lazily. Use a pointer so a failed optional link can
    // fall back on the very first draw too.
    const Program* selected = specialize ? &fast : &l.unified;
#ifdef IPAD_PARTICLE_COMPARE
    selected = particle_probe::enabled ? (reduced ? &l.small : &l.full) : &l.unified;
#endif
#ifdef IPAD_MIST_COMPARE
    if (test==VentTest::shader) selected=&l.vent;
#endif
    if (l.target && (!reduced || l.target != &target))
        finish();
    if (!reduced) {
        invalidate_draw_state();
        use_target();
        if (!prepare(0, 0))
            return false;
        if (!selected->program) selected=&l.unified;
        glstate::useProgram(selected->program);
        glstate::viewport(0, 0, (target.desc.width * target.scaleEighths + 4) / 8,
                         (target.desc.height * target.scaleEighths + 4) / 8);
        glstate::capability(GL_CULL_FACE, false);
        glstate::capability(GL_DEPTH_TEST, true);
        glstate::depthFunc(GL_NEVER + std::clamp(rs(R::kZFunc), 1u, 8u) - 1);
        glstate::depthMask(GL_FALSE);
        glstate::capability(GL_BLEND, true);
        glstate::activeTexture(GL_TEXTURE0);
        glstate::bindBuffer(GL_ARRAY_BUFFER, 0);
        glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        for (unsigned i = 0; i < 3; ++i)
            glstate::attribute(i, true);
    } else if (!l.target) {
        invalidate_draw_state();
        glstate::activeTexture(GL_TEXTURE0);
        unsigned w = (target.desc.width * target.scaleEighths + 4) / 8,
                 h = (target.desc.height * target.scaleEighths + 4) / 8;
        const auto scale = mobile_particles::divisor();
        if (!prepare((w + scale - 1) / scale, (h + scale - 1) / scale)) {
            use_target();
            return false;
        }
        l.target = &target;
        glstate::viewport(0, 0, l.width, l.height);
        glstate::capability(GL_CULL_FACE, false);
        glstate::capability(GL_DEPTH_TEST, false);
        glstate::depthMask(GL_FALSE);
        glstate::capability(GL_BLEND, true);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        glstate::useProgram(selected->program);
        glUniform2f(selected->inverse, 1.f / l.width, 1.f / l.height);
        glstate::activeTexture(GL_TEXTURE1);
        glstate::bindTexture(GL_TEXTURE_2D, target.attachment->depthTexture);
        glstate::activeTexture(GL_TEXTURE0);
        glstate::bindBuffer(GL_ARRAY_BUFFER, 0);
        glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        for (unsigned i = 0; i < 3; i++)
            glstate::attribute(i, true);
    }
    const auto& program=*selected;
#if defined(IPAD_MIST_COMPARE) || defined(IPAD_WORLD_PROFILE)
    static unsigned seen[8][4]{};
    const auto family=unsigned(atlas);
    const auto bit=1u<<(unsigned(shader.unlit)+2*unsigned(selected==&fast));
    if (family<4 && !(seen[kind][family]&bit)) {
        seen[kind][family]|=bit;
        SDL_Log("particle path fast=%d kind=%u atlas=%u unlit=%d ref=%u blend=%u/%u",
                int(selected==&fast),kind,family,int(shader.unlit),
                rs(R::kAlphaTestEnable)?(rs(R::kAlphaRef)&255):0,src,dst);
    }
#endif
    bool testDepth = reduced;
#ifdef IPAD_GURNEY_COST
    testDepth &= mobile_particles::costPass != mobile_particles::CostPass::noDepth;
#endif
    if (program.reduced >= 0) glUniform1i(program.reduced, testDepth);
#ifdef IPAD_PARTICLE_COMPARE
    auto& c = particle_probe::counts;
    ++(reduced ? c.reduced : c.full);
    c.specialized += program.program != l.unified.program;
    if ((program.inverse >= 0) != (reduced || !particle_probe::enabled)) ++c.errors;
#endif
    glUniform1f(program.flip, s.target == s.back ? 1.f : -1.f);
    if (atlas == mobile_particles::Atlas::water)
        glstate::bindTexture(GL_TEXTURE_2D, sprayAtlas.id);
    else if (atlas == mobile_particles::Atlas::groups)
        glstate::bindTexture(GL_TEXTURE_2D, groupAtlas.id);
    else if (atlas == mobile_particles::Atlas::effects)
        glstate::bindTexture(GL_TEXTURE_2D, effectAtlas.id);
    else
        upload(*tex->image);
    upload_transform(program.clip, b.transforms[0].data(), b.transforms[1].data(), b.transforms[2].data());
    glUniform3fv(program.factor, 1, b.pixel_constants[0].data());
    glUniform1f(program.fixedAlpha, b.pixel_constants[4][3]);
    glUniform1i(program.kind, kind);
    glUniform1i(program.unlit, shader.unlit);
    glUniform1f(program.cutoff, rs(R::kAlphaTestEnable) ? (rs(R::kAlphaRef) & 255) / 255.f : 0);
    // Store premultiplied colour and coverage. Additive sprites leave coverage unchanged.
    if (!reduced)
        glstate::blendFunc(src == kBlendOne ? GL_ONE : GL_SRC_ALPHA, dst == kBlendOne ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    else
        glstate::blendFuncSeparate(src == kBlendOne ? GL_ONE : GL_SRC_ALPHA, dst == kBlendOne ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA,
                        dst == kBlendOne ? GL_ZERO : GL_ONE, dst == kBlendOne ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 24, vertices);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, 24, vertices + 12);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 24, vertices + 16);
#ifdef IPAD_GURNEY_COST
    if (reduced && mobile_particles::costPass == mobile_particles::CostPass::noQuads)
        return true;
#endif
#ifdef IPAD_WORLD_PROFILE
    if (atlas == mobile_particles::Atlas::effects) {
        static unsigned drawn{};
        float v;
        std::memcpy(&v,vertices+20,sizeof v);
        const auto row = unsigned(v*mobile_particles::effectRows);
        if (row<mobile_particles::effectRows && !(drawn & (1u<<row))) {
            drawn |= 1u<<row;
            SDL_Log("effect draw row=%u quads=%u", row,quads);
        }
    }
#endif
#ifdef IPAD_MIST_COMPARE
    if (mobile_particles::ventDraw) {
        static unsigned logged{};
        const auto bit=1u<<unsigned(test);
        if (!(logged&bit)) {
            logged|=bit;
            SDL_Log("vent draw %u reduced=%d size=%ux%u kind=%u unlit=%d blend=%u/%u",unsigned(test),
                    int(reduced),l.width,l.height,kind,int(shader.unlit),src,dst);
        }
    }
    if (test==VentTest::contour && quads<=3) {
        // Trim four corners of each billboard, keeping the original UV mapping.
        struct Point { float x,y,z; uint32_t colour; float u,v; };
        static_assert(sizeof(Point)==24);
        Point polygon[24];
        GLushort triangles[54];
        for (unsigned q=0;q<quads;++q) {
            Point p[4];
            std::memcpy(p,vertices+96*q,96);
            for (unsigned j=0;j<8;++j) {
                const auto& a=p[j/2];
                const auto& b=p[(j/2+1)%4];
                const float f=j%2 ? .67f : .33f;
                polygon[8*q+j]={a.x+f*(b.x-a.x),a.y+f*(b.y-a.y),a.z+f*(b.z-a.z),a.colour,
                                a.u+f*(b.u-a.u),a.v+f*(b.v-a.v)};
            }
            for (unsigned j=0;j<6;++j) {
                auto* tri=triangles+18*q+3*j;
                tri[0]=8*q; tri[1]=8*q+j+1; tri[2]=8*q+j+2;
            }
        }
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,24,polygon);
        glVertexAttribPointer(1,4,GL_UNSIGNED_BYTE,GL_TRUE,24,&polygon[0].colour);
        glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,24,&polygon[0].u);
        glDrawElements(GL_TRIANGLES,quads*18,GL_UNSIGNED_SHORT,triangles);
    } else
#endif
    glDrawElements(GL_TRIANGLES, quads * 6, GL_UNSIGNED_SHORT, indices);
    if (reduced)
        rendered += quads;
    else {
        glstate::depthMask(GL_TRUE);
        invalidate_draw_state();
    }
    mobile::stats.particleQuads += quads;
    ++calls;
    return true;
}
void finish()
{
    auto& l = layer;
    if (!l.target)
        return;
    auto& img = *l.target;
    glstate::activeTexture(GL_TEXTURE1);
    glstate::bindTexture(GL_TEXTURE_2D, 0);
    glstate::activeTexture(GL_TEXTURE0);
    auto& s = state();
    const bool back = s.back && s.back->image.get() == &img;
    glstate::bindFramebuffer(GL_FRAMEBUFFER, back ? s.drawable : img.framebuffer);
    glstate::viewport(0, 0, (img.desc.width * img.scaleEighths + 4) / 8, (img.desc.height * img.scaleEighths + 4) / 8);
    glstate::useProgram(l.resolve);
    glstate::bindTexture(GL_TEXTURE_2D, l.texture);
    glstate::blendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    static constexpr GLfloat xy[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glstate::attribute(1, false);
    glstate::attribute(2, false);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, xy);
#ifdef IPAD_GURNEY_COST
    if (mobile_particles::costPass != mobile_particles::CostPass::noResolve)
#endif
    {
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        ++layers;
    }
    glstate::depthMask(GL_TRUE);
    l.target = nullptr;
    invalidate_draw_state();
}
void shutdown()
{
    sprayAtlas.reset();
    effectAtlas.reset();
    groupAtlas.reset();
    if (layer.fbo)
        glstate::deleteFramebuffers(1, &layer.fbo);
    if (layer.texture)
        glstate::deleteTextures(1, &layer.texture);
#ifdef IPAD_MIST_COMPARE
    if (layer.vent.program) glstate::deleteProgram(layer.vent.program);
#endif
    if (layer.colour.program) glstate::deleteProgram(layer.colour.program);
    if (layer.alpha.program) glstate::deleteProgram(layer.alpha.program);
    if (layer.unified.program)
        glstate::deleteProgram(layer.unified.program);
#ifdef IPAD_PARTICLE_COMPARE
    if (layer.full.program) glstate::deleteProgram(layer.full.program);
    if (layer.small.program) glstate::deleteProgram(layer.small.program);
#endif
    if (layer.resolve)
        glstate::deleteProgram(layer.resolve);
    layer = {};
    unavailable = false;
}
} // namespace particles
} // namespace render::gles
namespace render::mobile_particles {
bool outsideBuffer(const Point& eye, GpuVertexBuffer* buffer, unsigned first, unsigned stride, unsigned count)
{
    if (!buffer || buffer->locked || stride < 12 || uint64_t(first)+count > buffer->data.size()/stride)
        return false;
    return outsideStream(eye, buffer->data.data()+size_t(first)*stride, stride, count);
}
bool prepareSpray() { return mobile::enabled && gles::particles::loadSpray(); }
PlumeRule preparePlume(uint32_t label,uint32_t texture)
{
    return mobile::enabled ? gles::particles::loadPlume(label,texture) : PlumeRule{};
}
EffectClip prepareEffect(uint32_t texture)
{
    return mobile::enabled ? gles::particles::loadEffect(texture) : EffectClip{};
}
bool draw_grouped(GpuVertexBuffer* buffer, unsigned first, unsigned quads, unsigned stride,
                  GroupShape shape, unsigned segments, uint32_t texture, bool remapEffect)
{
    if (!mobile::enabled || !useMobileRenderer() || !buffer || buffer->locked || quads<2 ||
        quads>16384 || (stride!=16 && stride!=24) ||
        uint64_t(first)+4*quads > buffer->data.size()/stride) return false;
#ifdef IPAD_EFFECT_COMPARE
    if (!mergeEffects) return false;
#endif
    const auto clip = shape==GroupShape::sprites ? gles::particles::loadGroup(texture) : GroupClip{};
    static GroupBatch batch;
    const auto* src = buffer->data.data()+first*stride;
    const auto n = batch.build(src,quads,stride,segments,clip,frame_clock::get_time(),remapEffect);
    if (!n) return false;
    const bool submitted = clip
        ? gles::particles::submit(batch.data.data(),quad_indices(n),n,Atlas::groups)
        : draw_group_stream(batch.data.data(),stride,n);
#ifdef IPAD_WORLD_PROFILE
    if (submitted) {
        static unsigned seen{};
        const unsigned bit = 1u << unsigned(shape);
        if (!(seen&bit)) {
            seen |= bit;
            SDL_Log("particle group shape=%u texture=%08x quads=%u packed=%u",unsigned(shape),texture,quads,n);
        }
    }
#endif
    return submitted;
}

bool draw_quads(GpuVertexBuffer* buffer, unsigned first, unsigned count, Atlas atlas)
{
    if (!mobile::enabled || !buffer || buffer->locked || !count || count > 16384 ||
        uint64_t(first) + 4 * count > buffer->data.size() / 24)
        return false;
    const uint8_t* vertices = buffer->data.data() + first * 24;
#ifdef IPAD_WATER_SNAPSHOT
    if (!water_snapshot::select(vertices, count)) return true;
#endif
    if (gles::particles::submit(vertices, quad_indices(count), count, atlas))
        return true;
    // Generic fallback samples the original material, so restore its UVs.
    if (atlas == Atlas::effects) {
        constexpr float uv[4][2]{{0,0},{1,0},{1,1},{0,1}};
        for (unsigned i=0; i<count*4; ++i)
            std::memcpy(buffer->data.data() + (first+i)*24 + 16, uv[i%4], sizeof(uv[0]));
    }
    mobile::stats.fallbackQuads += count;
    return false;
}
void finish_layer() { gles::particles::finish(); }
} // namespace render::mobile_particles
