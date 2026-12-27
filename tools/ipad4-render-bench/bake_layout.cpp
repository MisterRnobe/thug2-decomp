// Host-only audit. Read the original scene and texture dictionary, never modify game data.
#define IPAD_BAKE_POTENTIAL_PROBE
#include "render_mobile/gles/bake_probe.h"
#include "engine/gfx/rt_vertex_attributes.h"
#include "formats/scene_format.h"
#include "formats/texture_format.h"
#include "bake_pixels.h"
#include "render_mobile/baked_texture.h"
#include "engine/gfx/gpu.h"
#include <filesystem>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace sf = scene_format;
namespace bake = render::mobile::bake;
using namespace render;
using Dict = std::unordered_map<unsigned, texture_format::TextureHeader>;

static std::vector<uint8_t> load(const std::string& path)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open " + path);
    return {std::istreambuf_iterator<char>(f), {}};
}

struct Baker {
    std::unordered_map<unsigned,texel::Image> images;
    std::ofstream pixels, manifest, pack;
    Baker(const std::filesystem::path& out, const std::string& city) {
        if (out.empty()) return;
        std::filesystem::create_directories(out);
        auto prefix=(out/city).string();
        pixels.exceptions(std::ios::failbit | std::ios::badbit);
        manifest.exceptions(std::ios::failbit | std::ios::badbit);
        pack.exceptions(std::ios::failbit | std::ios::badbit);
        pack.open(prefix+".bin",std::ios::binary);
        pack.write(reinterpret_cast<const char*>(&bake::magic),4);
        pixels.open(prefix+".rgba",std::ios::binary);
        manifest.open(prefix+".csv");
        manifest.precision(17);
        manifest<<"sector,mesh,material,offset,width,height,scale_u,scale_v,bias_u,bias_v,gain,alpha_ref,texture_alpha,covered,missed_faces,samples,mean_abs_rgb,mean_abs_alpha\n";
    }

    void texture(const texture_format::TextureHeader& h,const uint8_t* src,unsigned size) {
        if (!pixels.is_open()) return;
        using namespace gpu_value;
        if (h.compression!=1 && h.compression!=2 && h.compression!=5) return;
        const auto format=h.compression==5 ? kFormatDxt5 : kFormatDxt1;
        const unsigned pitch=((h.width+3)/4)*(format==kFormatDxt1 ? 8 : 16);
        if (!h.width || !h.height || h.width>4096 || h.height>4096 ||
            !texel::decode(format,h.width,h.height,{src,size},pitch,&images[h.checksum]))
            throw std::runtime_error("invalid compressed texture");
    }
};

static Dict dictionary(const std::string& path, Baker& baker)
{
    auto bytes = load(path);
    util::ByteReader reader(bytes);
    texture_format::DictionaryHeader dict;
    if (!texture_format::read_dictionary_header(reader, &dict)) throw std::runtime_error("bad texture dictionary");
    Dict result;
    for (int i = 0; i < dict.count; ++i) {
        texture_format::TextureHeader h;
        if (!texture_format::read_texture_header(reader, &h) || !reader.skip(h.palette_size))
            throw std::runtime_error("bad texture header");
        result[h.checksum] = h;
        for (unsigned j = 0; j < h.levels; ++j) {
            uint32_t size;
            const uint8_t* src;
            if (!texture_format::read_level(reader, &src, &size)) throw std::runtime_error("bad mip");
            if (!j) baker.texture(h,src,size);
        }
    }
    return result;
}

struct UV {
    double u, v;
    UV operator-(UV b) const { return {u-b.u, v-b.v}; }
};
static double cross(UV a, UV b) { return a.u*b.v - a.v*b.u; }
struct Vertex {
    std::array<UV, 4> uv;
    float xyz[3];
};
struct Triangle {
    const Vertex *p[3];
    UV base(int i) const { return p[i]->uv[0]; }
    double area2() const { return cross(base(1)-base(0), base(2)-base(0)); }
    UV map(UV point, unsigned pass) const {
        const auto d = point-base(0);
        const double a = cross(d, base(2)-base(0)) / area2();
        const double b = cross(base(1)-base(0), d) / area2();
        auto origin = p[0]->uv[pass];
        auto x = p[1]->uv[pass]-origin, y = p[2]->uv[pass]-origin;
        return {origin.u+a*x.u+b*y.u, origin.v+a*x.v+b*y.v};
    }
    bool flat3d() const {
        const auto *a=p[0]->xyz, *b=p[1]->xyz, *c=p[2]->xyz;
        for (int i=0; i<3; ++i) {
            int j=(i+1)%3;
            if (double(b[i]-a[i])*(c[j]-a[j]) != double(b[j]-a[j])*(c[i]-a[i])) return false;
        }
        return true;
    }
};

// Separating axes from both triangles. Edge and corner contact have no area.
static bool separated(const Triangle& a, const Triangle& b)
{
    const double sign = a.area2() < 0 ? -1 : 1;
    for (int i=0; i<3; ++i) {
        const auto origin = a.base(i);
        const auto edge = a.base((i+1)%3)-origin;
        int j = 0;
        while (j<3 && sign*cross(edge,b.base(j)-origin) <= 1e-12) ++j;
        if (j==3) return true;
    }
    return false;
}

// Equal affine maps agree throughout an intersection. Conservatively flag
// even integer offsets (potentially equivalent for repeating images).
static bool conflict(const Triangle& a, const Triangle& b, unsigned passes)
{
    for (unsigned pass=1; pass<passes; ++pass)
        for (int i=0; i<3; ++i) {
            UV d = a.map(b.base(i),pass)-b.p[i]->uv[pass];
            if (std::abs(d.u)>1e-5 || std::abs(d.v)>1e-5) return true;
        }
    return false;
}

struct Audit {
    const char* status = "layout";
    unsigned faces{}, overlaps{}, conflicts{}, collapsed{};
    double width{}, height{};
};

static void raster(Baker& baker, unsigned sector, unsigned index, const sf::Material& m,
                   const std::vector<Triangle>& triangles, UV lo, UV hi, const Audit& size, double alpha, const mobile::MeshView& view)
{
    using namespace bake_pixels;
    if (!baker.pixels.is_open()) return;
    std::array<const texel::Image*,4> images{};
    for (unsigned j=0;j<m.pass_count;++j) {
        auto it=baker.images.find(m.passes[j].texture);
        if (it==baker.images.end()) throw std::runtime_error("unsupported bake texture");
        images[j]=&it->second;
    }
    const double factor=std::min(.5,508./std::max(size.width,size.height));
    const int w=std::min(512,4+int(std::ceil(size.width*factor)));
    const int h=std::min(512,4+int(std::ceil(size.height*factor)));
    const double sx=(w-4)/(hi.u-lo.u), sy=(h-4)/(hi.v-lo.v);
    std::vector<Pixel> texels(w*h);
    std::vector<uint8_t> valid(w*h);
    unsigned missed=0,covered=0;
    double gain=1;
    auto shade = [&](const Triangle& t, UV uv) {
        return combine(m,alpha,[&](unsigned j) {
            UV q=j ? t.map(uv,j) : uv;
            return sample(*images[j],m.passes[j],q.u,q.v);
        });
    };
    for (const auto& t:triangles) {
        int left=w,top=h,right=0,bottom=0;
        for (int j=0;j<3;++j) {
            UV d=t.base(j)-lo;
            int x=int(d.u*sx)+2, y=int(d.v*sy)+2;
            left=std::min(left,x); top=std::min(top,y);
            right=std::max(right,x); bottom=std::max(bottom,y);
        }
        bool hit=false;
        for (int y=top;y<=bottom;++y) for (int x=left;x<=right;++x) {
            UV uv{lo.u+(x-1.5)/sx,lo.v+(y-1.5)/sy};
            bool inside=true;
            for (int j=0;j<3;++j)
                if (cross(t.base((j+1)%3)-t.base(j),uv-t.base(j))*t.area2()<0) inside=false;
            if (!inside) continue;
            hit=true;
            const int pos=y*w+x;
            if (valid[pos]) continue;
            auto& dst=texels[pos];
            dst=shade(t,uv);
            for (int c=0;c<3;++c) gain=std::max(gain,dst[c]);
            valid[pos]=1;
            ++covered;
        }
        if (!hit) ++missed;
    }
    // Dilate island boundaries twice, so linear filtering can read the gutter.
    for (int step=1;step<=2;++step) {
        for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
            int pos=y*w+x;
            if (valid[pos]) continue;
            for (int dy=-1;dy<=1 && !valid[pos];++dy) for (int dx=-1;dx<=1;++dx) {
                if (x+dx<0 || y+dy<0 || x+dx>=w || y+dy>=h) continue;
                int near=pos+dy*w+dx;
                if (valid[near] && valid[near]<=step) {
                    valid[pos]=step+1;
                    texels[pos]=texels[near];
                    break;
                }
            }
        }
    }
    texel::Image output{unsigned(w), unsigned(h), {}};
    output.texels.resize(w*h);
    for (size_t i=0;i<texels.size();++i)
        for (int c=0;c<4;++c)
            output.texels[i][c]=uint8_t(std::lround(255*std::clamp(texels[i][c]/(c==3 ? 1 : gain),0.,1.)));
    // Sample the quantized result with linear filtering. Compare before
    // diffuse lighting, without pretending these points represent screen area.
    sf::MaterialPass clamp{};
    clamp.address_u=clamp.address_v=1;
    double colourError=0,alphaError=0;
    unsigned samples=0;
    for (const auto& t:triangles) {
        for (int j=0;j<4;++j) {
            UV q{};
            for (int k=0;k<3;++k) {
                double weight = j==3 ? 1./3 : k==j ? .7 : .15;
                q.u+=t.base(k).u*weight;
                q.v+=t.base(k).v*weight;
            }
            auto source=shade(t,q);
            auto dest=sample(output,clamp,(2+(q.u-lo.u)*sx)/w,(2+(q.v-lo.v)*sy)/h);
            for (int k=0;k<3;++k)
                colourError+=std::abs(std::max(0.,source[k])-dest[k]*gain);
            alphaError+=std::abs(source[3]-dest[3]);
            ++samples;
        }
    }
    baker.manifest<<std::hex<<sector<<','<<std::dec<<index<<','<<std::hex<<m.checksum<<std::dec
        <<','<<baker.pixels.tellp()<<','<<w<<','<<h<<','<<sx/w<<','<<sy/h<<','
        <<(2-lo.u*sx)/w<<','<<(2-lo.v*sy)/h<<','<<gain<<','<<m.alpha_ref<<','
        <<bool(m.passes[0].flags&0x1000)<<','<<covered<<','<<missed<<','<<samples
        <<','<<colourError/(3*samples)<<','<<alphaError/samples<<'\n';
    baker.pixels.write(reinterpret_cast<const char*>(output.texels.data()),output.texels.size()*4);
    if (samples && !missed && colourError/(3*samples) <= .05) {
        bake::Header header{bake::fingerprint(view,m.checksum,m.pass_count),unsigned(w),unsigned(h),
            float(sx/w),float(sy/h),float((2-lo.u*sx)/w),float((2-lo.v*sy)/h),float(gain),
            unsigned(m.alpha_ref),unsigned(bool(m.passes[0].flags&0x1000)),0};
        baker.pack.write(reinterpret_cast<const char*>(&header),sizeof(header));
        baker.pack.write(reinterpret_cast<const char*>(output.texels.data()),output.texels.size()*4);
    }
}

static Audit inspect(Baker& baker, unsigned index, const sf::Sector& sector, const sf::SectorMesh& mesh, const sf::MeshBody& body,
                     const sf::Material& mat, const Dict& dict)
{
    if (mat.passes[0].flags & 0x40) return {"late"};
    if (sector.flags & sf::kBillboard || body.vertex_buffer_count != 1 || body.has_vertex_bytes ||
        body.level_count > 1 || !body.scaled.empty() || (body.vertex_types[0] & 14) != kFvfXyz) return {"dynamic"};
    auto blend = mat.passes[0].blend_mode & kBlendModeMask;
    if (mat.depth_bias || (mesh.flags & 0x100) || (mat.passes[0].flags & 0x10) ||
        (blend && blend != kBlendModeVertexTexAlpha)) return {"state"};
    bool vertexAlpha = false, previous = false;
    for (unsigned i=0; i<mat.pass_count; ++i) {
        auto& p = mat.passes[i];
        if (p.flags & (8|0x400)) return {"reflection"};
        if (p.flags & (1|2|0x800)) return {"animated"};
        const auto mode = p.blend_mode & kBlendModeMask;
        if (!i || (mode != 12 && mode != 13)) previous = !(p.flags & 0x1000);
        if (i && (mode == 1 || mode == 3 || mode == 5 || mode == 7 || mode == 9 ||
                  mode == 12 || mode == 13)) vertexAlpha |= previous;
        if (mode > 13) return {"state"};
        if (!dict.contains(p.texture)) return {"missing"};
    }
    const auto& base = dict.at(mat.passes[0].texture);
    auto attr = rt::vertex_attributes(body.vertex_types[0]);
    if (attr.uv_sets < mat.pass_count) return {};
    mobile::MeshView view{body.vertices,body.indices[0],body.vertex_count,body.stride,attr.colour,attr.uv};
    const auto kind = bake::classify(view,mat.pass_count,vertexAlpha,base.width,base.height);
    if (kind == bake::alpha) return {"alpha"};
    if (kind == bake::layout) return {};
    std::vector<Vertex> vertices(view.count);
    for (unsigned i=0; i<view.count; ++i) {
        auto data = view.bytes.data()+i*view.stride;
        auto& v = vertices[i];
        std::memcpy(v.xyz,data,12);
        for (unsigned j=0; j<mat.pass_count; ++j) {
            float uv[2];
            std::memcpy(uv,data+view.uv+j*8,8);
            v.uv[j]={uv[0],uv[1]};
        }
    }
    Audit a;
    std::vector<Triangle> triangles;
    UV lo{},hi{};
    for (size_t i=2; i<view.strip.size(); ++i) {
        Triangle t{{&vertices.at(view.strip[i-2]),&vertices.at(view.strip[i-1]),&vertices.at(view.strip[i])}};
        if (t.flat3d()) continue;
        if (std::abs(t.area2())<=1e-12) { ++a.collapsed; continue; }
        for (int j=0; j<3; ++j) {
            const auto v=t.base(j);
            if (!j && triangles.empty()) lo=hi=v;
            lo.u=std::min(lo.u,v.u); lo.v=std::min(lo.v,v.v);
            hi.u=std::max(hi.u,v.u); hi.v=std::max(hi.v,v.v);
        }
        for (const auto& other:triangles) {
            if (separated(t,other) || separated(other,t)) continue;
            ++a.overlaps;
            if (conflict(t,other,mat.pass_count)) ++a.conflicts;
        }
        triangles.push_back(t);
    }
    a.faces=triangles.size();
    a.width=(hi.u-lo.u)*base.width;
    a.height=(hi.v-lo.v)*base.height;
    if (!a.faces || a.collapsed) a.status="collapsed";
    else if (a.conflicts) a.status="conflict";
    else if (kind==bake::shared) a.status="shared";
    else a.status=kind==bake::small ? "small" : "large";
    if (a.faces && !a.collapsed && !a.conflicts)
        raster(baker,sector.checksum,index,mat,triangles,lo,hi,a,view.bytes[view.colour+3]/255.,view);
    return a;
}

static void scene(std::string path, const std::filesystem::path& out)
{
    if (!path.ends_with(".scn.xbx")) throw std::runtime_error("expected .scn.xbx");
    const auto name=path.substr(0,path.size()-8);
    const auto city=name.substr(name.rfind('/')+1);
    Baker baker(out,city);
    auto dict=dictionary(name+".tex.xbx",baker);
    auto data=load(path);
    sf::MemoryStream in(data.data(), data.size());
    in.skip(sf::kHeaderSize);
    std::unordered_map<unsigned,sf::Material> materials;
    for (auto n=sf::take<uint32_t>(in); n; --n) {
        sf::Material m{};
        if (!sf::read_material(in,&m)) throw std::runtime_error("bad material");
        materials[m.checksum]=std::move(m);
    }

    for (auto n=sf::take<uint32_t>(in); n; --n) {
        sf::Sector s{};
        if (!sf::read_sector(in,&s)) throw std::runtime_error("bad sector");
        for (unsigned i=0; i<s.mesh_count; ++i) {
            sf::SectorMesh mesh{};
            sf::MeshBody body;
            if (!sf::read_sector_mesh(in,&mesh) || !sf::read_mesh_body(in,&body))
                throw std::runtime_error("bad mesh");
            const auto& m=materials.at(mesh.material);
            if (m.pass_count<2) continue;
            auto a=inspect(baker,i,s,mesh,body,m,dict);
            std::printf("%s,%08x,%u,%08x,%u,%u,%s,%u,%u,%u,%u,%.17g,%.17g\n",city.c_str(),s.checksum,i,
                mesh.material,m.pass_count,m.alpha_ref,a.status,a.faces,a.overlaps,a.conflicts,a.collapsed,a.width,a.height);
        }
    }
    if (!in.ok()) throw std::runtime_error("truncated scene");
}

int main(int argc,char** argv) try {
    std::filesystem::path out;
    int start=1;
    if (argc>3 && std::string(argv[1])=="--bake") {out=argv[2]; start=3;}
    if (argc<=start) return 1;
    std::puts("city,sector,mesh,material,passes,alpha_ref,status,faces,overlap_pairs,conflict_pairs,collapsed,width,height");
    for (int i=start;i<argc;++i) scene(argv[i],out);
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
