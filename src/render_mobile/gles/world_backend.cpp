#ifdef IPAD_BOXES
#include "platform/boxes.h"
#include "platform/walk_cache.h"
#endif
#ifdef IPAD_RASTER_TEST
#include "render_mobile/gles/raster_test.h"
#endif
#ifdef IPAD_SECTORS
#include "render_mobile/sectors.h"
#endif
#ifdef IPAD_WORLD_ATLAS
#include "render_mobile/world_atlas.h"
#endif
#include "render_mobile/hlod_probe.h"
#include "render_mobile/gles/order_probe.h"
#include "atlas_probe.h"
#include "residency_probe.h"
#include "render_mobile/gles/world_probe.h"
#include "transform.h"
#include "client_layout.h"
#include "world_backend.h"
#include "render_mobile/world.h"
#include <cstdlib>
#include <cstring>
#if defined(IPAD_POSITION_PROBE) || defined(IPAD_POSITION16)
#include "render_mobile/position16.h"
#endif
#include <string>
#include <cstring>
#include "layers.h"
#include "gles_state.h"
#include <SDL3/SDL.h>
#include <cstddef>

#include "wait_trace.h"
#include "state_commands.h"
#include "stream_probe.h"
#include "dynamic_stream.h"
#ifdef IPAD_GPU_SKIN
#include "gpu_skin_cache.h"
#endif

namespace render::gles {
#ifdef IPAD_FACADES
bool bindHalf(Image&,bool,bool);
#endif
GLuint compile_shader(GLenum type, const char* source);
}

namespace render::mobile {
void bind_blend(Blend mode, uint8_t factor)
{
    glstate::blendEquation(subtractive(mode) ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD);
    if (mode == Blend::FixedAlpha || mode == Blend::FixedSubtract)
        glBlendColor(0, 0, 0, factor / 255.f);
    if (mode != Blend::Replace)
        glstate::capability(GL_BLEND, true);
    switch (mode) {
    case Blend::Replace:
        glstate::capability(GL_BLEND, false);
        break;
    case Blend::Alpha:
        glstate::blendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        break;
    case Blend::Subtract:
    case Blend::Add:
        glstate::blendFunc(GL_SRC_ALPHA, GL_ONE);
        break;
    case Blend::Modulate:
        glstate::blendFunc(GL_ZERO, GL_SRC_ALPHA);
        break;
    case Blend::Multiply:
        glstate::blendFunc(GL_ZERO, GL_SRC_COLOR);
        break;
    case Blend::FixedAlpha:
        glstate::blendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
        break;
    case Blend::FixedSubtract:
        glstate::blendFunc(GL_CONSTANT_ALPHA, GL_ONE);
        break;
    case Blend::Brighten:
        glstate::blendFunc(GL_DST_COLOR, GL_ONE);
        break;
    case Blend::Premultiplied:
        glstate::blendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        break;
    }
}
void bind_image(const Material& m)
{
    WORLD_DETAIL(image);
    auto& image = *reinterpret_cast<gles::Image*>(m.texture);
#ifdef IPAD_RASTER_TEST
    if(island::matprobe::active==island::matprobe::half){
        if(gles::bindHalf(image,m.repeatU,m.repeatV)){++island::matprobe::halfBinds;return;}
        ++island::matprobe::fullBinds;
    }
    if (raster_test::placeholder()) {
        // Keep real image metadata (especially opacity) and shader selection
        // identical in both legs. Only replace what the sampler reads.
        if (image.dirty || !image.texture) gles::upload(image,true);
        GLuint& name = raster_test::shared() ? raster_test::commonName : image.rasterCopy;
        const bool fresh = !name;
        if (fresh) glGenTextures(1,&name);
        raster_test::worldBinding=true;
        glstate::bindTexture(GL_TEXTURE_2D,name);
        raster_test::worldBinding=false;
        if (fresh) {
            const GLubyte pixel[]{128,128,128,255};
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            ++raster_test::counts.created;
            if (!name || glGetError()!=GL_NO_ERROR) {
                ++raster_test::counts.failures;
                SDL_Log("raster texture failed");
            }
        }
        return;
    }
    raster_test::worldBinding=true;
#endif
    gles::upload(image, true);
#ifdef IPAD_RASTER_TEST
    raster_test::worldBinding=false;
#endif
    const auto& d = image.desc;
    const bool pot = !(d.width & (d.width - 1)) && !(d.height & (d.height - 1));
    image.set_wrap(pot && m.repeatU ? GL_REPEAT : GL_CLAMP_TO_EDGE, pot && m.repeatV ? GL_REPEAT : GL_CLAMP_TO_EDGE);
}

#ifdef IPAD_RASTER_TEST
unsigned bind_resident(const Material& m, unsigned pinned)
{
    const auto& im=*reinterpret_cast<const gles::Image*>(m.texture);
    const auto& slots=glstate::cache.textures;
    const unsigned i=raster_test::choose(slots,im.texture,pinned);
    if (!im.texture || im.dirty || !slots[i].known || slots[i].value!=im.texture ||
        im.wrapS!=(m.repeatU?GL_REPEAT:GL_CLAMP_TO_EDGE) ||
        im.wrapT!=(m.repeatV?GL_REPEAT:GL_CLAMP_TO_EDGE)) {
        glstate::activeTexture(GL_TEXTURE0+i);
        bind_image(m);
    }
    return i;
}
#endif
namespace {
class World final : public Backend {
#ifdef IPAD_POSITION16
    using PageVertex = position16::Packed;
#else
    using PageVertex = Vertex;
#endif
    struct Stream {
        GLuint name{};
        size_t uploaded{};
#ifdef IPAD_STATIC_EBO
        GLuint elements{};
        size_t indexCount{};
#endif
    };
    std::vector<Stream> streams;
#if defined(IPAD_STATIC_EBO) && defined(IPAD_CITY_ROUTE)
    unsigned gpuDraws{}, clientDraws{}, gpuIndices{}, clientIndices{};
#endif
    static bool cacheUniforms()
    {
#ifdef IPAD_WORLD_UNIFORMS
        return true;
#else
        return gles::optimizeSubmission;
#endif
    }
    struct Program {
        GLuint program{};
#ifdef IPAD_RASTER_TEST
        GLint sampler{};
        unsigned selected{};
#endif
        GLint cutoff{}, tint{}, alpha{}, clip{}, flip{};
        bool failed{};
        bool hasView{}, hasMaterial{};
        View previousView{};
        std::array<float, 4> lastTint{};
        bool lastAlpha{};
        uint8_t lastCutoff{};
        bool prepare(const char* variant)
        {
            if (program)
                return true;
            if (failed)
                return false;
            failed = true;
            auto vertex = std::string(variant) +
#ifdef IPAD_POSITION16
                "#define PACK_POSITION\n"
#endif
                R"(
#ifdef SKIN
            attribute vec3 bone;
            attribute vec3 weight;
            uniform highp vec4 rows[120];
            vec3 pose(int i, vec4 v) {
                return vec3(dot(rows[i],v),dot(rows[i+1],v),dot(rows[i+2],v));
            }
#endif
#if defined(PACK_POSITION) && !defined(SKIN)
            attribute highp vec4 position;
#else
            attribute vec3 position;
#endif
            attribute vec4 colour;
            attribute vec2 uv;
            uniform mat4 clip;
            uniform float flip;
            varying lowp vec4 diffuse;
            varying mediump vec2 coord;
            void main(){
                vec4 v=vec4(position.xyz,1.0);
#if defined(PACK_POSITION) && !defined(SKIN)
                if (position.w < 0.0) {
                    highp float cells = -1.0-position.w;
                    highp vec3 tile = mod(floor(cells*vec3(1.0,0.03125,0.0009765625)),32.0);
                    v.xyz = position.xyz*0.0625 + (tile-15.5)*4096.0;
                }
#endif
#ifdef SKIN
                vec3 pos=pose(int(bone.x),v)*weight.x;
                if(weight.y!=0.0) pos+=pose(int(bone.y),v)*weight.y;
                if(weight.z!=0.0) pos+=pose(int(bone.z),v)*weight.z;
                v.xyz=pos;
#endif
                vec4 p=clip*v;
                p.y*=flip;
                p.z=2.0*p.z-p.w;
                gl_Position=p;
                diffuse=colour.bgra;
                coord=uv;
            })";
#ifdef IPAD_RASTER_TEST
            if (raster_test::simpleVertex() && !std::strstr(variant,"SHADOW")) {
                // Keep projection and texture coordinates. Approximate skin
                // with one rigid influence and drop per-vertex tint.
                vertex=std::string(variant)+R"(
                    attribute vec3 position;
                    attribute vec2 uv;
                    uniform mat4 clip;
                    uniform float flip;
                    varying lowp vec4 diffuse;
                    varying mediump vec2 coord;
                    #ifdef SKIN
                    attribute vec3 bone;
                    uniform highp vec4 rows[120];
                    #endif
                    void main(){
                        vec4 v=vec4(position,1.0);
                        #ifdef SKIN
                        int i=int(bone.x);
                        v.xyz=vec3(dot(rows[i],v),dot(rows[i+1],v),dot(rows[i+2],v));
                        #endif
                        vec4 p=clip*v;
                        gl_Position=vec4(p.x,p.y*flip,2.0*p.z-p.w,p.w);
                        diffuse=vec4(0.5);
                        coord=uv;
                    })";
            }
#endif
            const GLuint vs = gles::compile_shader(GL_VERTEX_SHADER, vertex.c_str());
            const auto fragment = std::string(variant) + R"(
            precision mediump float;
            varying lowp vec4 diffuse;
            varying mediump vec2 coord;
            uniform sampler2D image;
            uniform vec3 tint;
            uniform float cutoff;
            uniform bool textureAlpha;
            void main(){
                vec4 t=texture2D(image,coord);
                float a=textureAlpha?t.a:2.0*t.a*diffuse.a;
#ifdef SHADOW
                if(t.a<0.0039 || any(lessThan(coord,vec2(0.0))) || any(greaterThan(coord,vec2(1.0))))discard;
                gl_FragColor=vec4(vec3(160.0/255.0),1.0);
#else
#ifndef SOLID
                if(a<cutoff) discard;
#endif
                gl_FragColor=vec4(t.rgb*diffuse.rgb*tint,a);
#endif
            })";
            const char* pixels=fragment.c_str();
            std::string solidFragment;
            if (std::getenv("THUG2_WORLD_NO_DISCARD") && !std::strstr(variant, "SHADOW") &&
                !std::strstr(variant, "SKIN") && !std::strstr(variant, "SOLID")) {
                solidFragment = "#define SOLID 1\n" + fragment;
                pixels = solidFragment.c_str();
            }
#ifdef IPAD_RASTER_TEST
            std::string replacement;
            if (!std::strstr(variant,"SHADOW")) {
                namespace mp=island::matprobe;
                ++mp::compiled;
                if(mp::active>=mp::colour && mp::active<=mp::modulate){
                    replacement=mp::shade(false);pixels=replacement.c_str();
                }else if(mp::active==mp::noDiscard){
                    replacement="#define SOLID 1\n"+fragment;
                    if(std::strstr(variant,"SOLID")) replacement=fragment;
                    pixels=replacement.c_str();
                }else if (raster_test::constant()) pixels=raster_test::flatShader();
                else if (raster_test::noSamples()) {
                    replacement=raster_test::substitute+fragment;
                    pixels=replacement.c_str();
                }
            }
#endif
            const GLuint fs = gles::compile_shader(GL_FRAGMENT_SHADER, pixels);
            if (vs && fs) {
                program = glCreateProgram();
                glAttachShader(program, vs);
                glAttachShader(program, fs);
                glBindAttribLocation(program, 0, "position");
                glBindAttribLocation(program, 1, "colour");
                glBindAttribLocation(program, 2, "uv");
#ifdef IPAD_GPU_SKIN
                glBindAttribLocation(program, 3, "bone");
                glBindAttribLocation(program, 4, "weight");
#endif
                glLinkProgram(program);
            }
            if (vs)
                glDeleteShader(vs);
            if (fs)
                glDeleteShader(fs);
            GLint ok = 0;
            if (program)
                glGetProgramiv(program, GL_LINK_STATUS, &ok);
            if (!ok) {
                if (program)
                    glstate::deleteProgram(program);
                program = 0;
                SDL_Log("Mobile world shader unavailable, using compatibility renderer");
                return false;
            }
#ifdef IPAD_RASTER_TEST
            sampler=glGetUniformLocation(program,"image");
            selected=0;
#endif
            cutoff = glGetUniformLocation(program, "cutoff");
            tint = glGetUniformLocation(program, "tint");
            alpha = glGetUniformLocation(program, "textureAlpha");
            flip = glGetUniformLocation(program, "flip");
            clip = glGetUniformLocation(program, "clip");
            failed = false;
            return true;
        }

        void use(const View& v)
        {
            glstate::useProgram(program);

            // Uniforms survive program switches. Each linked program owns its cache.
            if (!cacheUniforms() || !hasView || previousView.world != v.world ||
                previousView.view != v.view || previousView.projection != v.projection)
                gles::upload_transform(clip, v.world.data(), v.view.data(), v.projection.data());
            if (!cacheUniforms() || !hasView || previousView.inverted != v.inverted)
                glUniform1f(flip, v.inverted ? -1.f : 1.f);
            if (cacheUniforms()) previousView = v;
            hasView = cacheUniforms();
        }

        void material(const Material& m)
        {
            const bool force = !cacheUniforms() || !hasMaterial;
            const bool setTint = force || lastTint != m.tint;
            const bool setAlpha = force || lastAlpha != m.textureAlpha;
            const bool setCutoff = cutoff >= 0 && (force || lastCutoff != m.alphaRef);
#if defined(IPAD_WORLD_UNIFORMS) && defined(IPAD_CITY_ROUTE)
            static unsigned calls{}, writes{}, possible{};
            possible += 2 + (cutoff >= 0);
            writes += setTint + setAlpha + setCutoff;
            if (++calls == 32768) {
                SDL_Log("uniforms writes=%u possible=%u", writes, possible);
                calls = writes = possible = 0;
            }
#endif
            if (setTint)
                glUniform3f(tint, 4 * m.tint[0], 4 * m.tint[1], 4 * m.tint[2]);
            if (setAlpha)
                glUniform1i(alpha, m.textureAlpha);
            if (setCutoff)
                glUniform1f(cutoff, m.alphaRef / 255.f);
            if (cacheUniforms()) {
                lastTint = m.tint;
                lastAlpha = m.textureAlpha;
                lastCutoff = m.alphaRef;
            }
            hasMaterial = cacheUniforms();
        }
    };
    Program normal{}, solid{}, shadow{};
#ifdef IPAD_GPU_SKIN
    Program skinned{}, skinnedSolid{};
    GLint boneRows{-1}, solidRows{-1};
    gpu_skin::UniformCache normalPalette{}, solidPalette{};
#endif
#ifdef IPAD_RASTER_TEST
    // Keep uniform caches and skin palette locations with the linked program.
    struct Variants {
        Program normal{},solid{},skin{},skinSolid{};
        GLint bones{-1},solidBones{-1};
        gpu_skin::UniformCache palette{},solidPalette{};
    } slots[8];
    unsigned slot{};
    void exchange(Variants& other){
        std::swap(normal,other.normal);
        std::swap(solid,other.solid);
        std::swap(skinned,other.skin);
        std::swap(skinnedSolid,other.skinSolid);
        std::swap(boneRows,other.bones);
        std::swap(solidRows,other.solidBones);
        std::swap(normalPalette,other.palette);
        std::swap(solidPalette,other.solidPalette);
    }
    void selectPrograms(){
        const unsigned next=raster_test::alternateWorld()?7u:island::matprobe::worldVariant();
        if(next==slot)return;
        exchange(slots[slot]);
        exchange(slots[next]);
        slot=next;
    }
#endif
    Program* active{};
    View camera{};
    Blend currentBlend{};
    bool writesDepth{};
    int twoSided{-1};
    GLuint lastArray{};
    ClientLayout client{};
    const gles::Image* lastImage{};
    bool lastU{}, lastV{};

public:
    bool begin(const View& v) override
    {
        WORLD_DETAIL(state);
#ifdef IPAD_RASTER_TEST
        selectPrograms();
#endif
        if (!normal.prepare(""))
            return false;
        gles::invalidate_draw_state();
        gles::use_target();
        camera = v;
        active = nullptr;
        twoSided = -1;
        lastArray = 0;
        client = {};
        lastImage = nullptr;
#ifdef IPAD_RASTER_TEST
        glstate::viewport(v.x, v.y, raster_test::extent(v.width), raster_test::extent(v.height));
#else
        glstate::viewport(v.x, v.y, v.width, v.height);
#endif
        glstate::capability(GL_DEPTH_TEST, true);
        glstate::depthMask(GL_TRUE);
        writesDepth = true;
        currentBlend = Blend::Replace;
        glstate::depthFunc(GL_LEQUAL);
        glstate::capability(GL_BLEND, false);
        glstate::frontFace(v.inverted ? GL_CCW : GL_CW);
        glstate::cullFace(GL_FRONT);
        glstate::activeTexture(GL_TEXTURE0);
        glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        for (unsigned i = 0; i < 3; i++)
            glstate::attribute(i, true);
        return true;
    }
    // One storage allocation per page. Only the appended suffix needs a
    // transfer for later source revisions or a second load into the scene.
    Stream& stream_for(unsigned page)
    {
        if (streams.size() <= page)
            streams.resize(page + 1);
        auto& stream = streams[page];
        if (!stream.name)
            glGenBuffers(1, &stream.name);
        return stream;
    }
    static bool upload(Stream& stream, const Page& geometry)
    {
        if (stream.uploaded == geometry.vertex_count())
            return true;
        const auto pending = geometry.pending(stream.uploaded);
        if (!stream.name || pending.empty())
            return false;
#ifdef IPAD_NOOP_COMPARE
        if (gles::noop::active) {
            ++gles::noop::cold;
            return true;
        }
#endif
        const void* data = pending.data();
#ifdef IPAD_POSITION16
        std::vector<PageVertex> packed(pending.size());
        for (size_t i=0; i<pending.size(); ++i) {
            if (!position16::encode(pending[i],packed[i])) return false;
#ifdef IPAD_POSITION_PROBE
            position16::worst2 = std::max(position16::worst2,position16::error2(pending[i],packed[i]));
#endif
        }
        data = packed.data();
#endif
        if (!stream.uploaded)
            glBufferData(GL_ARRAY_BUFFER, Page::capacity * sizeof(PageVertex), nullptr, GL_STATIC_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, stream.uploaded * sizeof(PageVertex), pending.size()*sizeof(PageVertex), data);
#ifdef IPAD_RELEASE_LEVEL_VERTICES
        // Never retire a CPU copy on an unconfirmed upload. Retry on next draw.
        if (const auto error = glGetError(); error != GL_NO_ERROR) {
            SDL_Log("Level VBO upload failed GL=%x", error);
            return false;
        }
#endif
#ifdef IPAD_POSITION_PROBE
        ++position16::uploads;
        position16::vertices += pending.size();
#endif
        stream.uploaded = geometry.vertex_count();
        ++stats.uploads;
        stats.uploadVertices += pending.size();
        return true;
    }
    void preload(std::span<Page> pages) override
    {
        // A loader without a current GL context leaves the first upload to draw().
        if (!SDL_GL_GetCurrentContext())
            return;
#ifdef IPAD_CITY_ROUTE
        const auto start = SDL_GetTicksNS();
        unsigned calls = 0, vertices = 0;
        size_t released = 0;
#endif
        GLint previous{};
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &previous);
#ifdef IPAD_STATIC_EBO
        GLint previousElements{};
        glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &previousElements);
#endif
        for (unsigned i = 0; i < pages.size(); ++i) {
            if (pages[i].vertices.empty())
                continue;
            auto& stream = stream_for(i);
            if (stream.uploaded < pages[i].vertex_count()) {
                glstate::bindBuffer(GL_ARRAY_BUFFER, stream.name);
#ifdef IPAD_CITY_ROUTE
                ++calls;
                vertices += pages[i].vertex_count() - stream.uploaded;
#endif
                if (!upload(stream, pages[i]))
                    continue;
            }
#ifdef IPAD_STATIC_EBO
            const auto& indices = pages[i].indices;
            if (stream.indexCount != indices.size() && !indices.empty()) {
                stream.indexCount = 0;
                if (!stream.elements) glGenBuffers(1, &stream.elements);
                if (stream.elements) {
                    glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER, stream.elements);
                    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint16_t),
                                 indices.data(), GL_STATIC_DRAW);
                    if (glGetError() == GL_NO_ERROR)
                        stream.indexCount = indices.size();
                    else
                        SDL_Log("Level EBO upload failed, retaining client indices");
                }
            }
#endif
#ifdef IPAD_RELEASE_LEVEL_VERTICES
            if (stream.uploaded == pages[i].vertex_count()) {
#ifdef IPAD_CITY_ROUTE
                released += pages[i].vertices.capacity() * sizeof(Vertex);
#endif
                pages[i].discard_uploaded(stream.uploaded);
            }
#endif
        }
#ifdef IPAD_STATIC_EBO
        glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER, previousElements);
#endif
        glstate::bindBuffer(GL_ARRAY_BUFFER, previous);
#ifdef IPAD_CITY_ROUTE
        SDL_Log("preload pages=%u uploads=%u vertices=%u ms=%.3f GL=%x", unsigned(pages.size()),
                calls, vertices, (SDL_GetTicksNS() - start) * 1e-6, glGetError());
        SDL_Log("level_staging released_bytes=%zu", released);
#endif
    }
#ifdef IPAD_RING_EBO
    // GLES 2 has no core fences. Rotate stores and replace storage on reuse
    // so the driver can retain any allocation still referenced by a draw.
    std::array<GLuint, 32> ring{};
    unsigned cursor{}, stores{}, draws{}, errors{};
    uint64_t indexBytes{};
    bool onGpu{};
    void upload_indices(std::span<const uint16_t> indices) override
    {
        auto& name = ring[cursor];
        cursor = (cursor + 1) % ring.size();
        if (!name) glGenBuffers(1, &name);
        glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER, name);
        if (name)
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size_bytes(), indices.data(), GL_STREAM_DRAW);
        const auto error = glGetError();
        onGpu = name && !error;
        if (!onGpu) {
            ++errors;
            glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
            SDL_Log("index upload failed GL=%x", error);
            return;
        }
        ++stores;
        indexBytes += indices.size_bytes();
    }
#endif
    void draw(unsigned page, const Page& geometry, const Material& m, std::span<const uint16_t> indices,
              [[maybe_unused]] Range resident) override
    {
        WORLD_DETAIL(state);
        client = {};
        auto& stream = stream_for(page);
        const bool changed = lastArray != stream.name;
        if (changed)
            glstate::bindBuffer(GL_ARRAY_BUFFER, stream.name);
        lastArray = stream.name;
        if (!upload(stream, geometry)) {
            lastArray = 0;
            return;
        }
        if (changed) {
#ifdef IPAD_POSITION16
            glVertexAttribPointer(0, 4, GL_SHORT, GL_FALSE, sizeof(PageVertex), nullptr);
#else
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(PageVertex), nullptr);
#endif
            glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(PageVertex),
                                  reinterpret_cast<void*>(offsetof(PageVertex, bgra)));
            glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(PageVertex),
                                  reinterpret_cast<void*>(offsetof(PageVertex, uv)));
        }
        bind(m);
        const void* address = indices.data();
#ifdef IPAD_RING_EBO
        if (onGpu) {
            address = reinterpret_cast<const void*>(uintptr_t(resident.first) * sizeof(uint16_t));
            ++draws;
            if (draws % 8192 == 0)
                SDL_Log("indexring %u %u %llu %u GL=%x", stores, draws, (unsigned long long)indexBytes, errors, glGetError());
        }
#endif
#ifdef IPAD_STATIC_EBO
        const bool available = resident.count && resident.first + resident.count <= stream.indexCount;
        glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER, available ? stream.elements : 0);
        if (available)
            address = reinterpret_cast<const void*>(uintptr_t(resident.first) * sizeof(uint16_t));
#ifdef IPAD_CITY_ROUTE
        ++(available ? gpuDraws : clientDraws);
        (available ? gpuIndices : clientIndices) += indices.size();
        if (gpuDraws + clientDraws == 16384) {
            SDL_Log("ebo gpu=%u client=%u gpu_indices=%u client_indices=%u GL=%x",
                    gpuDraws, clientDraws, gpuIndices, clientIndices, glGetError());
            gpuDraws = clientDraws = gpuIndices = clientIndices = 0;
        }
#endif
#endif
#ifdef IPAD_RESIDENCY_AUDIT
#ifdef IPAD_STATIC_EBO
        residency::record(residency::page, indices.size(), 0, !available);
#else
        residency::record(residency::page, indices.size());
#endif
#endif
#ifdef IPAD_ATLAS_PROBE
        atlas::probe.draw(page,m,resident);
#endif
#ifdef IPAD_ORDER_PROBE
        order_probe::probe.draw(page,m);
#endif
#ifdef IPAD_HLOD_PROBE
        hlod::draw();
#endif
#ifdef IPAD_WORLD_ATLAS
        ++world_atlas::counts.draws;
        world_atlas::counts.packedDraws += page>=8;
#endif
#ifdef IPAD_SECTORS
        ++sectors::counts.draws;
        sectors::counts.faces += indices.size()/3;
#endif
        WORLD_SCOPE(drawStatic);
#ifdef IPAD_RASTER_TEST
        island::matprobe::record(indices.size(),1,active->cutoff>=0);
        raster_test::record(indices.size());
#endif
        glDrawElements(GL_TRIANGLES, indices.size(), GL_UNSIGNED_SHORT, address);
#ifdef IPAD_POSITION_PROBE
        ++position16::draws;
#endif
        ++stats.issued;
    }
#ifdef IPAD_DYNAMIC_BATCH
    DynamicBatch pending;
    void drain()
    {
        if (pending.runs.empty()) return;
        const auto v = pending.mesh();
#ifdef IPAD_CITY_ROUTE
        ++dynamic_stream::blocks;
        dynamic_stream::bytes += v.bytes.size();
        dynamic_stream::draws += pending.runs.size();
#endif
        lastArray = 0;
        client = {};
        glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        const auto base = dynamic_stream::upload(v);
        attributes(base, v);
        for (const auto& run : pending.runs) {
            bind(run.material);
            WORLD_SCOPE(drawDirect);
#ifdef IPAD_RASTER_TEST
            island::matprobe::record(run.size,1,active->cutoff>=0);
        raster_test::record(run.size);
#endif
            glDrawElements(GL_TRIANGLE_STRIP, run.size, GL_UNSIGNED_SHORT, v.strip.data() + run.first);
            ++stats.issued;
        }
        pending.clear();
    }
#endif
    void strip(const MeshView& v, const Material& m)
    {
        WORLD_DETAIL(state);
#ifdef IPAD_DYNAMIC_BATCH
        if (!pending.append(v, m)) {
            drain();
            if (!pending.append(v, m)) return direct(v, m);
        }
#ifdef IPAD_CITY_ROUTE
        ++dynamic_stream::meshes;
#endif
#else
        direct(v, m);
#endif
    }
    void direct(const MeshView& v, const Material& m)
    {
        lastArray = 0;
#ifdef IPAD_STREAM_COMPARE
        Layer layer{};
        layer.surface = m;
        stream_probe::observe(camera, v, {&layer, 1});
        const auto base = stream_probe::bind(v);
#else
        glstate::bindBuffer(GL_ARRAY_BUFFER, 0);
        const auto base = reinterpret_cast<uintptr_t>(v.bytes.data());
#endif
        if (client.update(base, v)) attributes(base, v);
        bind(m);
        WORLD_SCOPE(drawDirect);
#ifdef IPAD_RASTER_TEST
        island::matprobe::record(v.strip.size(),1,active->cutoff>=0);
        raster_test::record(v.strip.size());
#endif
        glDrawElements(GL_TRIANGLE_STRIP, v.strip.size(), GL_UNSIGNED_SHORT, v.strip.data());
        ++stats.issued;
    }
    void attributes(uintptr_t base, const MeshView& v)
    {
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, v.stride, reinterpret_cast<const void*>(base));
        glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, v.stride, reinterpret_cast<const void*>(base + v.colour));
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, v.stride, reinterpret_cast<const void*>(base + v.uv));
    }
#ifdef IPAD_GPU_SKIN
    bool skinDraw(MeshView v, const Material& m, GLuint buffer, const float* rows, unsigned count)
    {
        WORLD_DETAIL(state);
        if (!skinned.prepare("#define SKIN\n")) return false;
        if (boneRows < 0) boneRows = glGetUniformLocation(skinned.program, "rows[0]");
        if (boneRows < 0) return false;
        lastArray = 0;
        client = {};
        glstate::bindBuffer(GL_ARRAY_BUFFER, buffer);
        v.stride = sizeof(gpu_skin::Input);
        attributes(0, v);
        glstate::attribute(3, true);
        glstate::attribute(4, true);
        glVertexAttribPointer(3, 3, GL_UNSIGNED_BYTE, GL_FALSE, v.stride, reinterpret_cast<void*>(24));
        glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, v.stride, reinterpret_cast<void*>(28));
        bind(m, true);
        auto& palette = active == &skinned ? normalPalette : solidPalette;
        if (palette.update(rows, count)) {
            glUniform4fv(active == &skinned ? boneRows : solidRows, count*3, rows);
        }
#ifdef IPAD_CITY_ROUTE
        else ++gpu_skin::reused;
#endif
        {
            WORLD_SCOPE(drawDirect);
#ifdef IPAD_RASTER_TEST
            island::matprobe::record(v.strip.size(),1,active->cutoff>=0);
        raster_test::record(v.strip.size());
#endif
            glDrawElements(GL_TRIANGLE_STRIP, v.strip.size(), GL_UNSIGNED_SHORT, v.strip.data());
            ++stats.issued;
        }
        glstate::attribute(3, false);
        glstate::attribute(4, false);
        return true;
    }
#endif
    void bind(const Material& src, [[maybe_unused]] bool skin = false)
    {
#ifdef IPAD_FACADES
        Material replacement;
        if(island::arch::decal){
            replacement=src;replacement.blend=Blend::Replace;replacement.writeDepth=true;
        }
        const Material& m=island::arch::decal ? replacement : src;
#else
        const Material& m=src;
#endif
#ifdef IPAD_WALK_GROUP
        const bool offset=m.bias && island::walk_cache::probe!=island::walk_cache::noOffset;
        glstate::capability(GL_POLYGON_OFFSET_FILL,offset);
        if(offset)glPolygonOffset(0,-float(m.bias));
#endif
        if (writesDepth != m.writeDepth) {
            writesDepth = m.writeDepth;
            glstate::depthMask(writesDepth ? GL_TRUE : GL_FALSE);
        }
        if (currentBlend != m.blend || m.blend == Blend::FixedAlpha || m.blend == Blend::FixedSubtract) {
            bind_blend(m.blend, m.factor);
            currentBlend = m.blend;
        }
        const auto* image = reinterpret_cast<gles::Image*>(m.texture);
#ifdef IPAD_RASTER_TEST
        unsigned unit=0;
        if (raster_test::test==raster_test::audit && raster_test::variant)
            raster_test::request(image->texture);
        if (raster_test::worldPool()) {
            unit=bind_resident(m,0);
            glstate::activeTexture(GL_TEXTURE0);
            lastImage=nullptr;
        } else
#endif
        if (lastImage != image || image->dirty || lastU != m.repeatU || lastV != m.repeatV) {
            bind_image(m);
            lastImage = image;
            lastU = m.repeatU;
            lastV = m.repeatV;
        }
        // On SGX even a conditional discard disables early visibility rejection.
        // Select the solid program only when no fragment could fail the test.
        Program* next = &normal;
#ifdef IPAD_GPU_SKIN
        if (skin) {
            next = &skinned;
            if ((!m.alphaRef || (m.textureAlpha && image->opaque)) && skinnedSolid.prepare("#define SKIN\n#define SOLID\n")) {
                if (solidRows < 0) solidRows = glGetUniformLocation(skinnedSolid.program, "rows[0]");
                if (solidRows >= 0) {
                    next = &skinnedSolid;
                    ++stats.solid;
                }
            }
        } else
#endif
        if ((!m.alphaRef || (m.textureAlpha && image->opaque)) && solid.prepare("#define SOLID\n")) {
            next = &solid;
            ++stats.solid;
        }
        if (active != next) {
            active = next;
            active->use(camera);
        }
        if (!gles::optimizeSubmission || twoSided != m.twoSided) {
            twoSided = m.twoSided;
            if (m.twoSided)
                glstate::capability(GL_CULL_FACE, false);
            else
                glstate::capability(GL_CULL_FACE, true);
        }
#ifdef IPAD_RASTER_TEST
        if (active->selected!=unit) {
            glUniform1i(active->sampler,unit);
            active->selected=unit;
            ++raster_test::counts.samplers;
        }
#endif
        active->material(m);
    }
    bool project(GpuTexture* texture, const void* vertices, unsigned count)
    {
        View v{};
        if (!texture || !count || !current_view(v) || !shadow.prepare("#define SHADOW\n") || !begin(v))
            return false;
        shadow.use(v);
        glstate::capability(GL_CULL_FACE, false);
        glstate::depthMask(GL_FALSE);
        writesDepth = false;
        currentBlend = Blend::Multiply;
        bind_blend(currentBlend);
        glstate::capability(GL_POLYGON_OFFSET_FILL, true);
        glPolygonOffset(0, -1);
        gles::upload(*texture->image);
        texture->image->set_wrap(GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
        glstate::bindBuffer(GL_ARRAY_BUFFER, 0);
        glstate::attribute(1, false);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 20, vertices);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 20, static_cast<const uint8_t*>(vertices) + 12);
#ifdef IPAD_RASTER_TEST
        raster_test::record(count);
#endif
        glDrawArrays(GL_TRIANGLES, 0, count);
        ++stats.issued;
        glstate::capability(GL_POLYGON_OFFSET_FILL, false);
        ++stats.direct;
        ++stats.shadows;
        end();
        return true;
    }
    void shutdown()
    {
#ifdef IPAD_RASTER_TEST
        if (raster_test::commonName) glstate::deleteTextures(1,&raster_test::commonName);
        raster_test::commonName=0;
        for(auto& bank:slots){
            for(auto* p:{&bank.normal,&bank.solid,&bank.skin,&bank.skinSolid})
                if(p->program)glstate::deleteProgram(p->program);
            bank={};
        }
        slot=0;
#endif
#ifdef IPAD_RING_EBO
        glstate::deleteBuffers(ring.size(), ring.data());
        ring = {};
        cursor = 0;
        onGpu = false;
#endif
#ifdef IPAD_DYNAMIC_BATCH
        dynamic_stream::release();
#endif
#ifdef IPAD_STREAM_COMPARE
        stream_probe::release();
#endif
#ifdef IPAD_GPU_SKIN
        gpu_skin::release();
        boneRows = solidRows = -1;
        normalPalette = solidPalette = {};
        for (auto* p : {&normal, &solid, &shadow, &skinned, &skinnedSolid}) {
#else
        for (auto* p : {&normal, &solid, &shadow}) {
#endif
            if (p->program)
                glstate::deleteProgram(p->program);
            *p = {};
        }
    }
    void end() override
    {
#ifdef IPAD_ATLAS_PROBE
        atlas::probe.previous = nullptr;
#endif
        WORLD_DETAIL(state);
#ifdef IPAD_DYNAMIC_BATCH
        drain();
#endif
#if defined(IPAD_STATIC_EBO) || defined(IPAD_RING_EBO)
        glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
#endif
#ifdef IPAD_WALK_GROUP
        glstate::capability(GL_POLYGON_OFFSET_FILL,false);
#endif
        if (!writesDepth)
            glstate::depthMask(GL_TRUE);
        if (subtractive(currentBlend))
            glstate::blendEquation(GL_FUNC_ADD);
        if (currentBlend != Blend::Replace)
            glstate::capability(GL_BLEND, false);
        gles::invalidate_draw_state();
    }
    void reset() override
    {
#ifdef IPAD_GPU_SKIN
        gpu_skin::release();
#endif
        for (auto& stream : streams) {
#ifdef IPAD_STATIC_EBO
            if (stream.elements)
                glstate::deleteBuffers(1, &stream.elements);
#endif
            if (stream.name)
                glstate::deleteBuffers(1, &stream.name);
        }
        streams.clear();
    }
};
} // namespace
bool draw_shadow(GpuTexture* texture, const void* vertices, unsigned count)
{
    return static_cast<World&>(world_backend()).project(texture, vertices, count);
}
void shutdown_world() { static_cast<World&>(world_backend()).shutdown(); }
#ifdef IPAD_GPU_SKIN
bool draw_skin(const MeshView& v, const Material& m, unsigned buffer, const float* rows, unsigned count)
{
    return static_cast<World&>(world_backend()).skinDraw(v, m, buffer, rows, count);
}
#endif
void draw_strip(const MeshView& input, const Material& material)
{
    static_cast<World&>(world_backend()).strip(input, material);
}
#ifdef IPAD_BOXES
void draw_far_boxes() {
    using namespace island::boxes;
#ifdef IPAD_FACADES
    if(island::relief::resident::active ? island::relief::resident::frame.empty() : indices.empty())return;
#else
    if(indices.empty())return;
#endif
#ifdef IPAD_FACADES
    static GLint eye=-1;
    struct Program {GLuint id; GLint matrix,sign;};
    static Program variants[3]{};
    auto& [program,clip,flip]=variants[haze ? 2 : unsigned(textured)];
    static GLuint names[2]{};
    const bool useRelief=island::relief::qem || island::relief::selected;
    auto& atlasName=names[useRelief];
    auto& texels=useRelief ? island::relief::pixels : pixels;
    if(textured && !atlasName){
        glstate::activeTexture(GL_TEXTURE0);
        glGenTextures(1,&atlasName);
        glstate::bindTexture(GL_TEXTURE_2D,atlasName);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,side,side,0,GL_RGBA,GL_UNSIGNED_BYTE,texels.data());
        if(!atlasName||glGetError()!=GL_NO_ERROR){++island::errors;return;}
        std::vector<uint8_t>().swap(texels);
    }
#else
    static GLuint program{};
    static GLint clip,flip;
#endif

    if(!program){
        auto vs=gles::compile_shader(GL_VERTEX_SHADER,
#ifdef IPAD_FACADES
            haze ? R"(
            attribute highp vec3 xyz;
            attribute highp vec2 facadeUV;
            varying mediump vec2 coord;
            varying lowp float mist;
            uniform highp mat4 clip;
            uniform highp mat4 eye;
            uniform highp float flip;
            void main(){
                highp vec4 p=clip*vec4(xyz,1.0);
                highp float metres=length((eye*vec4(xyz,1.0)).xyz)*0.0254;
                mist=0.48*smoothstep(52.0,145.0,metres);
                coord=facadeUV;
                gl_Position=vec4(p.x,p.y*flip,2.0*p.z-p.w,p.w);
            })" :
#endif
            R"(
            attribute highp vec3 xyz;
            attribute highp vec2 facadeUV;
            varying mediump vec2 coord;
            uniform highp mat4 clip;
            uniform highp float flip;
            void main(){
                highp vec4 p=clip*vec4(xyz,1.0);
                coord=facadeUV;
                gl_Position=vec4(p.x,p.y*flip,2.0*p.z-p.w,p.w);
            })");
        auto fs=gles::compile_shader(GL_FRAGMENT_SHADER,
#ifdef IPAD_FACADES
            haze ? R"(
                precision mediump float;
                uniform sampler2D facadeMap;
                varying mediump vec2 coord;
                varying lowp float mist;
                void main(){
                    lowp vec4 c=texture2D(facadeMap,coord);
                    gl_FragColor=vec4(mix(c.rgb,vec3(0.69,0.75,0.80),mist),c.a);
                })" :
            textured ? R"(
                precision mediump float;
                uniform sampler2D facadeMap;
                varying mediump vec2 coord;
                void main(){ gl_FragColor=texture2D(facadeMap,coord); })" :
#endif
            R"(
            void main(){ gl_FragColor=vec4(0.52,0.50,0.47,1.0); })");
        program=glCreateProgram();
        glAttachShader(program,vs);
        glAttachShader(program,fs);
        glBindAttribLocation(program,0,"xyz");
        glBindAttribLocation(program,1,"facadeUV");
        glLinkProgram(program);
        glDeleteShader(vs);
        glDeleteShader(fs);
        GLint ok=0;
        glGetProgramiv(program,GL_LINK_STATUS,&ok);
        if(!ok){ ++island::errors; return; }
        clip=glGetUniformLocation(program,"clip");
        flip=glGetUniformLocation(program,"flip");
#ifdef IPAD_FACADES
        if(haze){
            eye=glGetUniformLocation(program,"eye");
            if(eye<0){++island::errors;return;}
        }
#endif
    }
    View v{};
    auto& driver=world_backend();
    if(!current_view(v) || !driver.begin(v)){ ++island::errors; return; }
    glstate::useProgram(program);
    gles::upload_transform(clip,v.world.data(),v.view.data(),v.projection.data(),
#ifdef IPAD_FACADES
                           haze ? eye :
#endif
                           -1);
    glUniform1f(flip,v.inverted ? -1.f : 1.f);
    glstate::capability(GL_CULL_FACE,false);
#ifdef IPAD_FACADES
    if(island::relief::resident::active){
        namespace data=island::relief::resident;
        using VertexData=island::relief::Corner;
        static GLuint vbo{},ebo{};
        static unsigned uploaded{};
        const bool first=!vbo;
        if(first){
            glGenBuffers(1,&vbo);
            glGenBuffers(1,&ebo);
        }
        glstate::bindBuffer(GL_ARRAY_BUFFER,vbo);
        glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);
        if(first){
            glBufferData(GL_ARRAY_BUFFER,data::pool.size()*sizeof(VertexData),data::pool.data(),GL_STATIC_DRAW);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER,65536*sizeof(uint16_t),nullptr,GL_DYNAMIC_DRAW);
        }
        if(uploaded!=data::revision){
            glBufferSubData(GL_ELEMENT_ARRAY_BUFFER,0,data::frame.size()*sizeof(uint16_t),data::frame.data());
            if(!vbo||!ebo||glGetError()!=GL_NO_ERROR){++island::errors;driver.end();return;}
            uploaded=data::revision;
#ifndef IPAD_GAME_LOD
            if(island::mode!='J')
                SDL_Log("resident upload %u %u %u",uploaded,first?unsigned(data::pool.size()):0u,unsigned(data::frame.size()));
            else
#endif
            {
                ++island::drive::counts.uploads;
                island::drive::counts.bytes+=data::frame.size()*sizeof(uint16_t);
            }
        }
        glstate::attribute(0,true);
        glstate::attribute(1,true);
        glstate::attribute(2,false);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(VertexData),nullptr);
        glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,sizeof(VertexData),
                              reinterpret_cast<const void*>(offsetof(VertexData,uv)));
        glstate::activeTexture(GL_TEXTURE0);
        glstate::bindTexture(GL_TEXTURE_2D,atlasName);
        glDrawElements(GL_TRIANGLES,GLsizei(data::frame.size()),GL_UNSIGNED_SHORT,nullptr);
        glstate::bindBuffer(GL_ARRAY_BUFFER,0);
        glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
        ++calls;
        driver.end();
        return;
    }
#endif

    glstate::bindBuffer(GL_ARRAY_BUFFER,0);
    glstate::bindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
    glstate::attribute(0,true);
    glstate::attribute(1,false);
    glstate::attribute(2,false);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Point),vertices.data());
#ifdef IPAD_FACADES
    if(textured){
        glstate::activeTexture(GL_TEXTURE0);
        glstate::bindTexture(GL_TEXTURE_2D,atlasName);
        glstate::attribute(1,true);
        glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,sizeof(coords[0]),coords.data());
    }
#endif
    glDrawElements(GL_TRIANGLES,GLsizei(indices.size()),GL_UNSIGNED_SHORT,indices.data());
    ++calls;
    driver.end();
}
#endif
Backend& world_backend()
{
    static World driver;
    return driver;
}
} // namespace render::mobile
