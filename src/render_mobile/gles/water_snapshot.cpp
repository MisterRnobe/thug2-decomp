#include "render_mobile/water_snapshot.h"
#include "jump_trace.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace render::water_snapshot {
namespace {
namespace tr = gles::trace;
struct Header {
    uint32_t magic = 0x314a4457, tick{}, batches{};
    float rider[3]{}, orientation[16]{}, position[4]{}, lens[3]{};
};
struct Draw { uint32_t label, texture, ribbon, count; };
static_assert(sizeof(Header)==116 && sizeof(Draw)==16);
struct Batch { Draw draw; std::vector<uint8_t> data; bool used{}; };
Header header;
std::vector<Batch> batches;
constexpr unsigned stride = 96, maxQuads = 16384, maxBatches = 512;
unsigned slot{}, rendered{}, matched{}, skipped{}, quads{};
bool recording{}, playing{}, loaded{}, active{}, complete{};
maths::Mat4 basis;
maths::Vec4 origin;
constexpr unsigned block = 60;
// Bits 0/1 select ribbons/all sprites. Bits 2/3 isolate the remote
// valve/end effects and the remaining sprites respectively.
constexpr unsigned masks[]{3,1,2,0,5,9,4,8,8,4,9,5,0,2,1,3};
bool distant(uint32_t id)
{
    switch (id) {
    case 0xeef23ee1u: case 0xed56711eu: // ValveSpurt05, 05a
    case 0x77fb6f5bu: case 0xc67b22ddu: // ValveSpurt06, 06a
    case 0xc7d1d6efu: case 0x5ed88755u: // EndSpurt01, 02
    case 0x9cc65623u: // EndFoam01
        return true;
    default:
        return false;
    }
}
struct Sample { uint64_t time, swap; unsigned hits, extra, quads; };
Sample samples[block*std::size(masks)]{};
std::string path(const char* name)
{
    const char* tmp=std::getenv("TMPDIR");
    return std::string(tmp ? tmp : ".")+"/thug2-dj-"+name+".bin";
}
bool readFile(FILE* f)
{
    if (fread(&header,sizeof header,1,f)!=1 || header.magic!=0x314a4457 ||
        !header.batches || header.batches>maxBatches || header.tick<300 || header.tick>=540) return false;
    auto valid=[](float v){return std::isfinite(v) && std::abs(v)<1e6f;};
    for (float v:header.orientation) if (!valid(v)) return false;
    for (float v:header.position) if (!valid(v)) return false;
    for (float v:header.rider) if (!valid(v)) return false;
    for (float v:header.lens) if (!valid(v) || v<=0) return false;
    if (header.lens[0]>=180 || header.lens[1]>5 || header.lens[2]>10) return false;
    unsigned remaining=maxQuads;
    batches.resize(header.batches);
    for (auto& b:batches) {
        auto& d=b.draw;
        if (fread(&d,sizeof d,1,f)!=1 || d.ribbon>1 || !d.count || d.count>remaining) return false;
        remaining-=d.count;
        b.data.resize(stride*d.count);
        if (fread(b.data.data(),stride,d.count,f)!=d.count) return false;
        for (unsigned i=0;i<b.data.size();i+=4) {
            if (i%24==12) continue;
            float v;
            std::memcpy(&v,b.data.data()+i,4);
            if (!valid(v)) return false;
        }
    }
    if (fgetc(f)!=EOF || ferror(f)) return false;
    for (unsigned i=0;i<4;i++) {
        const auto* v=header.orientation+4*i;
        basis.row[i]={v[0],v[1],v[2],v[3]};
    }
    auto* p=header.position;
    origin={p[0],p[1],p[2],p[3]};
    return true;
}
bool save()
{
    const char* names[]{"before","inside","after"};
    const auto name=path(names[slot]), temp=name+".part";
    FILE* f=fopen(temp.c_str(),"wb");
    if (!f) return false;
    header.batches=batches.size();
    bool ok=header.batches && header.batches<=maxBatches && quads<=maxQuads && !skipped &&
            fwrite(&header,sizeof header,1,f)==1;
    for (auto& b:batches)
        ok=ok && fwrite(&b.draw,sizeof(Draw),1,f)==1 &&
           fwrite(b.data.data(),stride,b.draw.count,f)==b.draw.count;
    return fclose(f)==0 && ok && std::rename(temp.c_str(),name.c_str())==0;
}
}
bool replaying()
{
    if (!loaded) {
        loaded=true;
        if (auto* f=fopen(path("input").c_str(),"rb")) {
            playing=readFile(f);
            fclose(f);
            SDL_Log("snapshot load ok=%d tick=%u batches=%u",playing,header.tick,header.batches);
            if (!playing) {
                SDL_Log("snapshot failed invalid input");
                complete=true;
            }
        }
    }
    return playing;
}
void begin()
{
    active=recording=false;
    if (complete || tr::cancelled || !tr::tick) return;
    matched=skipped=quads=0;
    label=texture=0;
    ribbon=false;
    if (replaying()) {
        if (tr::tick<200) return;
        for (auto& b:batches) b.used=false;
        active=true;
    } else {
        constexpr float threshold[]{2300,1700,1230};
        if (slot>=3 || tr::tick<360 || tr::tick>=540 || tr::riderZ>threshold[slot]) return;
        batches.clear();
        header={};
        header.tick=tr::tick;
        header.rider[0]=tr::riderX; header.rider[1]=tr::riderY; header.rider[2]=tr::riderZ;
        active=recording=true;
    }
}
void camera(const maths::Mat4*& orientation, const maths::Vec4*& position, CameraLens& lens, bool sky)
{
    if (!active) return;
    if (playing) {
        orientation=&basis;
        if (!sky) position=&origin;
        lens={header.lens[0],header.lens[1],header.lens[2]};
    } else if (!sky) {
        for (unsigned i=0;i<4;++i) {
            auto& v=orientation->row[i];
            auto* p=header.orientation+4*i;
            p[0]=v.x; p[1]=v.y; p[2]=v.z; p[3]=v.w;
        }
        header.position[0]=position->x; header.position[1]=position->y;
        header.position[2]=position->z; header.position[3]=position->w;
        header.lens[0]=lens.angle; header.lens[1]=lens.aspect; header.lens[2]=lens.zoom;
    }
}
bool select(const uint8_t*& data,unsigned& count)
{
    if (!active) return true;
    if (recording) {
        if (!count || count>maxQuads-quads || batches.size()>=maxBatches) { ++skipped; return true; }
        batches.push_back({{label,texture,unsigned(ribbon),count},{data,data+stride*count}});
        quads+=count;
        return true;
    }
    for (auto& b:batches) {
        const auto& d=b.draw;
        if (b.used || d.label!=label || d.texture!=texture || d.ribbon!=unsigned(ribbon)) continue;
        b.used=true;
        ++matched;
        const unsigned group = ribbon ? 1u : (2u | (distant(d.label) ? 4u : 8u));
        if (!(masks[rendered/block] & group)) return false;
        count=d.count;
        data=b.data.data();
        quads+=count;
        return true;
    }
    ++skipped;
    return false;
}
void frame(uint64_t ns,uint64_t swap)
{
    if (!active) return;
    active=false;
    if (recording) {
        const bool ok=save();
        SDL_Log("snapshot saved %u %u %u %u %d",slot,header.tick,header.batches,quads,ok);
        if (++slot==3) { complete=true; SDL_Log("snapshot recorded"); }
        return;
    }
    // The valve scripts start asynchronously. Do not time a partial set of
    // materials, or skip slow frames selectively once measurement starts.
    if (!rendered && matched != batches.size()) {
        if (tr::tick > 1000) {
            SDL_Log("snapshot failed waiting for emitters %u/%u",matched,unsigned(batches.size()));
            complete=true;
        }
        return;
    }
    if (!rendered) SDL_Log("snapshot ready tick=%u",tr::tick);
    samples[rendered++]={ns,swap,matched,skipped,quads};
    if (rendered!=std::size(samples)) return;
    complete=true;
    for (unsigned i=0;i<rendered;i++) {
        const auto& s=samples[i];
        SDL_Log("snapshot sample %u %u %u %u %u %.4f %.4f",i,masks[i/block],s.hits,s.extra,s.quads,
                s.time*1e-6,s.swap*1e-6);
    }
    SDL_Log("snapshot replayed");
}
}
