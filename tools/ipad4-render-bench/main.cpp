// CPU microbenchmarks. No engine startup, GPU, texture decoding or frame pacing.
#include "formats/scene_format.h"
#include "render_mobile/visibility.h"
#include "render_mobile/strip_batch.h"
#include <algorithm>
#include <arm_neon.h>
#include <cassert>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <mach/mach_time.h>
#include <memory>
#include <unordered_map>

namespace rm = render::mobile;
namespace sf = scene_format;
struct Leg { const char* name; float x,y,z,yaw; };
#include "routes.h"
static_assert(std::size(BA)==15 && std::size(BO)==15 && std::size(BE)==15);

struct Mesh {
    rm::Bounds b;
    sf::MeshBody body;
    const sf::Material* mat;
    unsigned flags;
    rm::MeshView view() const {
        return {body.vertices,body.indices[0],body.vertex_count,body.stride,body.offsets[0],body.offsets[2]};
    }
};
struct Scene {
    std::unordered_map<unsigned,sf::Material> materials;
    std::vector<std::unique_ptr<Mesh>> meshes;
    std::vector<rm::Bounds> bounds;
    rm::Visibility tree;
    void read(const char* path) {
        auto* f=fopen(path,"rb");
        if(!f){perror(path);exit(1);}
        fseek(f,0,SEEK_END);
        const long size=ftell(f);
        assert(size>0 && size<100000000);
        rewind(f);
        std::vector<unsigned char> bytes(size);
        if(fread(bytes.data(),1,size,f)!=size_t(size)) abort();
        fclose(f);
        sf::MemoryStream in(bytes.data(),bytes.size());
        in.skip(sf::kHeaderSize);
        for(auto n=sf::take<uint32_t>(in); n; --n){
            sf::Material m{};
            if(!sf::read_material(in,&m)) abort();
            materials[m.checksum]=std::move(m);
        }
        for(auto n=sf::take<uint32_t>(in);n;--n){
            sf::Sector s{};
            if(!sf::read_sector(in,&s)) abort();
            for(unsigned j=0;j<s.mesh_count;++j){
                sf::SectorMesh h{};
                auto m=std::make_unique<Mesh>();
                if(!sf::read_sector_mesh(in,&h)||!sf::read_mesh_body(in,&m->body)) abort();
                m->b={h.centre,h.radius};
                m->mat=&materials.at(h.material);
                m->flags=h.flags;
                bounds.push_back(m->b);
                meshes.push_back(std::move(m));
            }
        }
        tree.build(bounds);
    }
};

// Conservative 60 m distance test. Use identical arithmetic and lane order.
constexpr float range=60.f/0.0254f;
bool inside(rm::Bounds b, Leg p){
    float x=b.centre[0]-p.x,y=b.centre[1]-p.y,z=b.centre[2]-p.z,r=b.radius+range;
    return x*x+y*y+z*z<=r*r;
}
using Mask=std::vector<uint32_t>;
void neon(const std::vector<float>& a,Leg p,Mask& out){
    size_t i=0;
    for(;i+4<=out.size();i+=4){
        auto v=vld4q_f32(a.data()+4*i);
        auto x=vsubq_f32(v.val[0],vdupq_n_f32(p.x));
        auto y=vsubq_f32(v.val[1],vdupq_n_f32(p.y));
        auto z=vsubq_f32(v.val[2],vdupq_n_f32(p.z));
        auto r=vaddq_f32(v.val[3],vdupq_n_f32(range));
        auto d=vaddq_f32(vaddq_f32(vmulq_f32(x,x),vmulq_f32(y,y)),vmulq_f32(z,z));
        vst1q_u32(out.data()+i,vcleq_f32(d,vmulq_f32(r,r)));
    }
    for(;i<out.size();++i){
        rm::Bounds b;
        memcpy(&b,a.data()+4*i,sizeof b);
        out[i]=-unsigned(inside(b,p));
    }
}

// A model of immutable first-pass state, not the driver's actual draw command.
struct Command {
    unsigned key,tex,blend,flags,u,v,alpha,stride,indices;
    std::array<float,3> tint;
    bool operator==(const Command&) const=default;
};
Command make(const Mesh& m){
    auto& mat=*m.mat;
    auto& p=mat.passes[0];
    return {mat.checksum,p.texture,p.blend_mode,p.flags,p.address_u,p.address_v,
            mat.alpha_ref,m.body.stride,m.body.index_counts[0],p.color};
}
template<class F> double timed(F f,int loops){
    auto start=mach_absolute_time();
    for(int k=0;k<loops;++k){
        f();
        asm volatile("" ::: "memory");
    }
    auto elapsed=mach_absolute_time()-start;
    mach_timebase_info_data_t info;
    mach_timebase_info(&info);
    return double(elapsed)*info.numer/info.denom/1000/loops;
}
template<class A,class B> void compare(const char* label,A a,B b,int loops){
    std::array<double,9> x,y;
    a();b();
    for(int i=0;i<9;++i){
        if(i%2) {y[i]=timed(b,loops); x[i]=timed(a,loops);}
        else {x[i]=timed(a,loops); y[i]=timed(b,loops);}
    }
    std::sort(x.begin(),x.end());std::sort(y.begin(),y.end());
    printf(" %s=%.3f/%.3f",label,x[4],y[4]);
}
bool compatible(const Mesh& a,const Mesh& b){
    auto& mat=*a.mat;
    return a.mat==b.mat && mat.pass_count==1 && !mat.sort_flag &&
        !mat.passes[0].blend_mode && !mat.passes[0].texture_key_count &&
        mat.color_anims.empty() && a.flags==b.flags &&
        a.body.vertex_types==b.body.vertex_types && a.body.offsets==b.body.offsets &&
        a.body.stride==b.body.stride && a.body.shader==b.body.shader;
}
void run(const char* map,const Leg (&route)[15]){
    Scene s;
    char path[128];
    snprintf(path,sizeof path,"%s/%s.scn.xbx",map,map);
    s.read(path);
    std::vector<Command> cache;
    for(auto& m:s.meshes) cache.push_back(make(*m));
    printf("map %s meshes=%zu command_bytes=%zu\n",map,cache.size(),cache.size()*sizeof(Command));
    for(auto p:route){
        std::vector<unsigned> ids,draws;
        float angle=p.yaw*0.01745329252f,dx=sinf(angle),dz=cosf(angle);
        auto visible=[&](rm::Bounds b){
            float x=b.centre[0]-p.x,z=b.centre[2]-p.z;
            float depth=x*dx+z*dz;
            return inside(b,p) && fabsf(x*dz-z*dx)<=depth+1.414214f*b.radius &&
                   fabsf(b.centre[1]-p.y)<=0.75f*depth+1.25f*b.radius;
        };
        s.tree.visit([&](auto b,unsigned){return visible(b);},[&](unsigned i){ids.push_back(i);});
        std::sort(ids.begin(),ids.end());
        std::vector<rm::Bounds> packed;
        for(auto i:ids){
            auto b=s.bounds[i];
            packed.push_back(b);
            auto v=s.meshes[i]->view();
            if(visible(b) &&
               v.strip.size()>=3 && v.count && v.stride>=12 && v.count*v.stride<=v.bytes.size())
                draws.push_back(i);
        }
        assert(!draws.empty());
        printf("%s %s candidates=%zu draws=%zu",map,p.name,ids.size(),draws.size());
        Mask ref(ids.size()),out(ids.size());
        auto linked=[&]{
#pragma clang loop vectorize(disable)
            for(size_t j=0;j<ids.size();++j) ref[j]=-unsigned(inside(s.meshes[ids[j]]->b,p));
        };
        auto dense=[&]{
#pragma clang loop vectorize(disable)
            for(size_t j=0;j<ids.size();++j) out[j]=-unsigned(inside(s.bounds[ids[j]],p));
        };
        auto scalar=[&]{
#pragma clang loop vectorize(disable)
            for(size_t j=0;j<ids.size();++j) out[j]=-unsigned(inside(packed[j],p));
        };
        static_assert(sizeof(rm::Bounds)==4*sizeof(float));
        std::vector<float> flat(ids.size()*4);
        memcpy(flat.data(),packed.data(),flat.size()*sizeof(float));
        auto simd=[&]{neon(flat,p,out);};
        auto gather=[&]{
            for(size_t j=0;j<ids.size();++j) memcpy(flat.data()+4*j,&s.bounds[ids[j]],sizeof(rm::Bounds));
            simd();
        };
        linked();dense();assert(ref==out);
        scalar();assert(ref==out);
        simd();assert(ref==out);
        gather();assert(ref==out);
        compare("layout",linked,dense,80);
        compare("neon",scalar,simd,80);
        compare("gather",dense,gather,80);
        std::vector<Command> a(draws.size()),b(draws.size());
        auto build=[&]{for(size_t j=0;j<draws.size();++j)a[j]=make(*s.meshes[draws[j]]);};
        auto reuse=[&]{for(size_t j=0;j<draws.size();++j)b[j]=cache[draws[j]];};
        compare("commands",build,reuse,100);
        assert(a==b);

        // Only consecutive compatible strips. Never reorder or cross a rejected mesh.
        rm::StripBatch batch;
        std::vector<unsigned> groups;
        size_t bytes=0;
        for(size_t j=0;j<draws.size();){
            auto& first=*s.meshes[draws[j]];
            size_t end=j+1;
            unsigned total=first.view().count;
            while(end<draws.size()){
                auto& m=*s.meshes[draws[end]];
                if(!compatible(first,m)||total+m.view().count>rm::Page::capacity)break;
                total+=m.view().count;
                ++end;
            }
            groups.push_back(end-j);
            j=end;
        }
        std::vector<rm::MeshView> views(draws.size());
        auto separate=[&]{
            for(size_t j=0;j<draws.size();++j)views[j]=s.meshes[draws[j]]->view();
        };
        auto merged=[&](bool check){
            size_t j=0,k=0;
            for(auto n:groups){
                if(n==1){views[k++]=s.meshes[draws[j++]]->view();continue;}
                batch.clear();
                rm::Material state{};
                state.texture=s.meshes[draws[j]]->mat->passes[0].texture;
                for(unsigned t=0;t<n;++t){
                    auto v=s.meshes[draws[j++]]->view();
                    auto base=batch.mesh().count;
                    if(!batch.append(v,state))abort();
                    if(check){
                        auto all=batch.mesh();
                        assert(!memcmp(all.bytes.data()+base*v.stride,v.bytes.data(),v.count*v.stride));
                        auto start=all.strip.size()-v.strip.size();
                        assert(start%2==0);
                        for(size_t i=0;i<v.strip.size();++i)assert(all.strip[start+i]==base+v.strip[i]);
                        bytes+=v.count*v.stride+v.strip.size_bytes();
                    }
                }
                // Consume each batch immediately. Its scratch buffers are reused.
                views[k++]=batch.mesh();
                asm volatile("" ::: "memory");
            }
            assert(j==draws.size());
        };
        merged(true);
        compare("batch",separate,[&]{merged(false);},10);
        printf(" saved=%zu bytes=%zu\n",draws.size()-groups.size(),bytes);
        fflush(stdout);
    }
}
// Model incremental uploads with a CPU mirror. The file reader supplies
// raw mesh attributes, without runtime material changes or visibility tests.
static void replay_pages(const char* path)
{
    Scene scene;
    scene.read(path);
    rm::Page full, staged;
    std::vector<rm::Vertex> mirror;
    std::unordered_map<const sf::Material*, unsigned> uses;
    unsigned accepted = 0, rejected = 0, pages = 0, transfers = 0, vertices = 0;
    auto upload = [&] {
        const auto tail = staged.pending(mirror.size());
        if (!tail.empty()) {
            mirror.insert(mirror.end(), tail.begin(), tail.end());
            ++transfers;
        }
        assert(mirror.size() == full.vertices.size());
        assert(staged.indices == full.indices);
        if (!mirror.empty())
            assert(!std::memcmp(mirror.data(), full.vertices.data(), mirror.size()*sizeof(rm::Vertex)));
        assert(staged.discard_uploaded(mirror.size()));
        assert(staged.vertices.capacity() == 0 && staged.vertex_count() == mirror.size());
    };
    auto finish = [&] {
        upload();
        if (!mirror.empty()) ++pages;
        full = {};
        staged = {};
        mirror.clear();
    };
    for (const auto& m : scene.meshes) {
        if (m->mat->pass_count != 1 || (m->mat->passes[0].flags & (1 | 8 | 0x400))) continue;
        const auto view = m->view();
        if (view.count > rm::Page::capacity - staged.vertex_count()) finish();
        rm::Range a{}, b{};
        const bool ok = full.append(view, a);
        const bool test = staged.append(view, b);
        assert(ok == test && a.first == b.first && a.count == b.count);
        if (!ok) {
            std::fprintf(stderr, "%s rejected vertices=%u stride=%u colour=%u uv=%u indices=%zu max=%u\n",
                         path, view.count, view.stride, view.colour, view.uv, view.strip.size(),
                         view.strip.empty() ? 0u : unsigned(*std::max_element(view.strip.begin(), view.strip.end())));
            ++rejected;
            continue;
        }
        ++uses[m->mat];
        vertices += view.count;
        if (++accepted % 97 == 0) upload();
    }
    finish();
    assert(transfers >= pages);
    printf("%s single=%u materials=%zu pages=%u transfers=%u vertices=%u bytes=%zu rejected=%u\n",
           path, accepted, uses.size(), pages, transfers, vertices, vertices*sizeof(rm::Vertex), rejected);
}

int main(int argc, char** argv){
    if (argc > 2 && !std::strcmp(argv[1], "--pages")) {
        for (int i = 2; i < argc; ++i) replay_pages(argv[i]);
        return 0;
    }
    puts("CPU median us per static view, baseline/alternative");
    run("BA",BA);run("BO",BO);run("BE",BE);
    puts("PASS");
}
