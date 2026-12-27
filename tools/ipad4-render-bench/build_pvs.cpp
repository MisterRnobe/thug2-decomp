// Mac-only generator for the original BE/BA/BO diagnostic maps.
#include "render_mobile/pvs.h"
#include "render_mobile/pass_queue.h"
#include "formats/scene_format.h"
#include "formats/collision_format.h"
#include <filesystem>
#include <fstream>
#include <set>
#include <stdexcept>

namespace sf = scene_format;
namespace cf = collision_format;
namespace fs = std::filesystem;
using namespace render::mobile;
using namespace render::mobile::pvs;
using Bytes = std::vector<uint8_t>;
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
Bytes load(const fs::path& path)
{
    std::ifstream f(path,std::ios::binary);
    if (!f) throw std::runtime_error(path.string());
    return {std::istreambuf_iterator<char>(f),{}};
}
template<class T> T get(const Bytes& data, size_t i)
{
    require(i<=data.size() && data.size()-i>=sizeof(T),"truncated data");
    T t;
    std::memcpy(&t,data.data()+i,sizeof(t));
    return t;
}

// Match only the compiled LevelGeometry + Occluder + CreatedAtStart template
// and direct Name assignments using that template. Not a general QB decoder.
std::set<uint32_t> names(const Bytes& data)
{
    std::set<uint32_t> templates, ids;
    const uint8_t suffix[]{7,3,1,22,0x60,0xe6,0xb4,0x12,7,22,0x36,0x35,0x4d,0xbf,1,22,
                            0xe1,0x9f,0x54,0x4e,1,22,0xb9,0x52,0x25,0x7c};
    for (size_t i=0; i+5+sizeof(suffix)<=data.size(); ++i)
        if (data[i]==22 && !std::memcmp(data.data()+i+5,suffix,sizeof(suffix)))
            templates.insert(get<uint32_t>(data,i+1));
    const uint8_t prefix[]{22,0xf9,0x81,0xdc,0xa1,7,22};
    for (size_t i=0; i+17<=data.size(); ++i)
        if (!std::memcmp(data.data()+i,prefix,sizeof(prefix)) && data[i+11]==1 && data[i+12]==22 &&
            templates.contains(get<uint32_t>(data,i+13)))
            ids.insert(get<uint32_t>(data,i+7));
    require(!ids.empty(),"no supported QB occluder templates");
    return ids;
}

std::vector<Quad> walls(const Bytes& file, std::set<uint32_t> ids)
{
    cf::CollisionHeader h{};
    cf::CollisionLayout l{};
    require(cf::lay_out_collision(file,&h,&l) && h.version==10 &&
            cf::check_collision_objects(file,h,l),"invalid collision layout");
    std::vector<Quad> result;
    for (int i=0; i<h.object_count; ++i) {
        size_t o = 32+i*64;
        auto name = get<uint32_t>(file,o);
        if (!ids.erase(name)) continue;
        require(get<uint16_t>(file,o+6)==4 && get<uint16_t>(file,o+8)==2 &&
                file[o+10]==1 && file[o+11]==1,"unexpected occluder layout");
        size_t v = l.vertices-uintptr_t(file.data())+get<uint32_t>(file,o+48);
        size_t f = l.faces-uintptr_t(file.data())+get<uint32_t>(file,o+12);
        // Insert face 2's non-shared vertex between the shared pair in face 1.
        auto a = get<std::array<uint8_t,3>>(file,f+4);
        auto b = get<std::array<uint8_t,3>>(file,f+12);
        std::set<int> unique(a.begin(),a.end());
        unique.insert(b.begin(),b.end());
        require(unique==std::set<int>{0,1,2,3} && std::set<int>(a.begin(),a.end()).size()==3 &&
                std::set<int>(b.begin(),b.end()).size()==3,"invalid face indices");
        auto extra = *std::find_if(b.begin(),b.end(),[&](int j){return std::find(a.begin(),a.end(),j)==a.end();});
        Quad q{name,{}};
        auto point = [&](unsigned j) {
            auto p = get<Point>(file,o+16);
            for (int k=0; k<3; ++k) p[k] += get<uint16_t>(file,v+6*j+2*k)*.0625f;
            return p;
        };
        unsigned n=0;
        for (int j=0; j<3; ++j) {
            q.corners[n++] = point(a[j]);
            if (std::find(b.begin(),b.end(),a[(j+2)%3])==b.end()) q.corners[n++] = point(extra);
        }
        result.push_back(q);
    }
    require(ids.empty(),"missing collision object");
    return result;
}

std::vector<Bounds> spheres(const Bytes& data)
{
    std::vector<Bounds> result;
    sf::MemoryStream in(data.data(), data.size());
    in.skip(sf::kHeaderSize);
    for (auto n=sf::take<uint32_t>(in); n; --n) {
        sf::Material m{};
        require(sf::read_material(in,&m),"bad material");
    }
    for (auto n=sf::take<uint32_t>(in); n; --n) {
        sf::Sector s{};
        require(sf::read_sector(in,&s),"bad sector");
        for (unsigned i=0; i<s.mesh_count; ++i) {
            sf::SectorMesh m{};
            sf::MeshBody body;
            require(sf::read_sector_mesh(in,&m) && sf::read_mesh_body(in,&body),"bad mesh");
            if (m.radius>0 && m.radius<100000 && std::all_of(m.centre.begin(),m.centre.end(),
                [](float f){ return std::abs(f)<1000000; })) result.push_back({m.centre,m.radius});
        }
    }
    require(in.ok() && !result.empty(),"invalid scene");
    std::sort(result.begin(),result.end(),Table::less);
    result.erase(std::unique(result.begin(),result.end()),result.end());
    return result;
}

struct Vec {
    double x,y,z;
    Vec(double a,double b,double c):x(a),y(b),z(c) {}
    Vec(Point p):x(p[0]),y(p[1]),z(p[2]) {}
    Vec operator-(Vec b) const {return {x-b.x,y-b.y,z-b.z};}
    Vec operator+(Vec b) const {return {x+b.x,y+b.y,z+b.z};}
    Vec operator*(double s) const {return {x*s,y*s,z*s};}
    double dot(Vec b) const {return x*b.x+y*b.y+z*b.z;}
    Vec cross(Vec b) const {return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    double len() const {return std::sqrt(dot(*this));}
};
struct Plane {
    Vec n{0,0,0};
    double d{};
    double value(Vec p) const {return n.dot(p)+d;}
};
struct Volume {
    Plane planes[33];
    // For any fixed target point, the signed edge test is affine in
    // the eye. Thus it suffices to cover the sphere at all 8 corners.
    bool make(const Quad& q, Point lo)
    {
        Vec a=q.corners[0], b=q.corners[1], c=q.corners[2], d=q.corners[3];
        Vec normal=(b-a).cross(d-a);
        if (!(normal.len()>1 && normal.dot(c-a)==0)) return false;
        normal=normal*(1/normal.len());
        Vec centre=(a+b+c+d)*.25;
        for (unsigned i=0; i<4; ++i) {
            Vec u=q.corners[i], v=q.corners[(i+1)%4], w=q.corners[(i+2)%4];
            if (!((v-u).cross(w-v).dot(normal)>1)) return false;
        }
        auto p=planes;
        if (normal.dot(Vec(lo)-a)>0) normal=normal*(-1);
        *p++={normal,-normal.dot(a)};
        for (unsigned k=0; k<8; ++k) {
            auto corner=lo;
            for (int j=0; j<3; ++j) if (k&(1u<<j)) corner[j]+=step[j];
            Vec eye=corner;
            if (!(normal.dot(eye-a)<-1)) return false;
            for (unsigned i=0; i<4; ++i) {
                Vec u=q.corners[i], v=q.corners[(i+1)%4];
                auto n=(v-u).cross(eye-u);
                if (!(n.len()>1)) return false;
                n=n*(1/n.len());
                if (n.dot(centre-u)<0) n=n*(-1);
                *p++={n,-n.dot(u)};
            }
        }
        return true;
    }
    bool hides(const Bounds& b) const
    {
        for (auto& plane : planes)
            if (!(plane.value(b.centre)>b.radius+1.0)) return false;
        return true;
    }
};

// Independent intersection test for generated bits. Intersect the eye ray
// with the wall, then test the hit against the edges in the wall plane.
bool crosses(const Quad& q, Vec eye, Vec target)
{
    Vec a=q.corners[0], b=q.corners[1], d=q.corners[3];
    Vec normal=(b-a).cross(d-a);
    double t=normal.dot(a-eye)/normal.dot(target-eye);
    if (!(t>0 && t<1)) return false;
    auto hit=eye+(target-eye)*t;
    for (unsigned j=0;j<4;++j) {
        Vec u=q.corners[j],v=q.corners[(j+1)%4];
        if (!((v-u).cross(hit-u).dot(normal)>0)) return false;
    }
    return true;
}

void generate(Table& t)
{
    auto& h=t.header;
    h.meshes=t.bounds.size();
    h.quads=t.walls.size();
    for (int j=0;j<3;++j) {
        float low=1e8f, high=-1e8f;
        for (auto& q:t.walls) for (auto& a:q.corners) {
            require(std::abs(a[j])<1000000,"invalid occluder");
            low=std::min(low,a[j]);
            high=std::max(high,a[j]);
        }
        float extra=2600;
        h.origin[j]=std::floor((low-extra)/step[j])*step[j];
        h.dims[j]=unsigned(std::ceil((high+(j==1 ? 1000 : extra)-h.origin[j])/step[j]));
        require(h.dims[j]<=512,"unexpected extent");
    }
    require(uint64_t(t.cells())*t.words()<=8*1024*1024,"grid too large");
    t.bits.resize(t.cells()*t.words());
    uint64_t hidden=0, nearby=0, rays=0;
    unsigned contributing=0;
    std::vector<Volume> volumes(h.quads);
    std::vector<unsigned> active;
    std::set<unsigned> used;
    for (unsigned id=0;id<t.cells();++id) {
        auto lo=h.origin;
        auto rem=id;
        for (unsigned j=0;j<3;++j) {
            lo[j]+=step[j]*(rem%h.dims[j]);
            rem/=h.dims[j];
        }
        active.clear();
        for (unsigned k=0;k<t.walls.size();++k)
            if (volumes[k].make(t.walls[k],lo)) active.push_back(k);
        bool changed=false;
        for (unsigned i=0;i<t.bounds.size();++i) {
            auto& s=t.bounds[i];
            double dist=0;
            for (int j=0;j<3;++j) {
                double dx=s.centre[j]-std::clamp(s.centre[j],lo[j],lo[j]+step[j]);
                dist+=dx*dx;
            }
            // Outside the diagnostic range leave the bit clear (fail open).
            double limit=60/.0254+s.radius;
            if (dist>limit*limit) continue;
            ++nearby;
            for (auto k:active) {
                if (!volumes[k].hides(s)) continue;
                t.bits[id*t.words()+i/32] |= 1u<<(i%32);
                used.insert(k);
                changed=true;
                ++hidden;
                Vec centre=Vec(lo)+Vec(step)*.5;
                require(crosses(t.walls[k],centre,s.centre),"ray escaped");
                ++rays;
                if (hidden%101==1) {
                    for (int n=0;n<8;++n) {
                        auto eye=lo;
                        for (int axis=0;axis<3;++axis) if (n&(1<<axis)) eye[axis]+=step[axis];
                        for (int axis=0;axis<3;++axis) for (int sign:{-1,1}) {
                            auto target=s.centre;
                            target[axis]+=s.radius*sign;
                            require(crosses(t.walls[k],eye,target),"sphere ray escaped");
                            ++rays;
                        }
                    }
                }
                break;
            }
        }
        contributing+=changed;
    }
    // Only contributing walls must remain active in the runtime scene.
    auto sourceCount=h.quads;
    std::vector<Quad> required;
    for (auto k:used) required.push_back(t.walls[k]);
    require(!required.empty(),"no proven occlusions");
    t.walls=std::move(required);
    h.quads=t.walls.size();
    h.checksum=t.digest();
    std::printf("spheres=%u walls=%zu/%u cells=%u/%u hidden=%llu nearby=%llu rays=%llu bytes=%zu\n",
        h.meshes,used.size(),sourceCount,contributing,t.cells(),(unsigned long long)hidden,
        (unsigned long long)nearby,(unsigned long long)rays,t.bits.size()*4);
}

void test()
{
    Quad wall{1,{{{-1000,-1000,0},{1000,-1000,0},{1000,1000,0},{-1000,1000,0}}}};
    Volume v;
    require(v.make(wall,{-315,-157,-900}) && v.hides({{0,0,500},20}),"behind");
    require(!v.hides({{0,0,-10},1}) && !v.hides({{0,0,10},10}),"touching");
    require(!v.make(wall,{0,0,-2}),"cell crosses wall");
    require(v.make(wall,{-315,-157,300}) && v.hides({{0,0,-500},10}),"reverse");
    require(!v.hides({{2000,0,-500},1}),"corner can see");
    Filter filter;
    auto& t=filter.table;
    t.header.dims={2,1,1};
    t.header.meshes=1;
    t.bounds={{{1,2,3},4}};
    t.bits={1,0};
    t.walls={wall};
    struct Poly { uint32_t checksum; bool enabled; std::array<Point,4> corners; };
    Poly p{1,true,wall.corners};
    require(filter.ready(std::array{p}),"enabled wall");
    p.enabled=false;
    require(!filter.ready(std::array{p}),"disabled wall");
    p.enabled=true;
    p.corners[0][1]+=1;
    require(!filter.ready(std::array{p}),"changed wall");
    std::vector<Bounds> live(34,t.bounds[0]);
    live[7].radius=5;
    filter.bind(live);
    PassQueue queue;
    queue.start(34,true);
    std::array<uint32_t,2> words{~0u,3u},movers{2u,2u};
    require(filter.apply({0,0,0},words,movers,queue.mask)==31 && words[0]==130 && words[1]==2,
            "movers or unknown sphere culled");
    std::vector<unsigned> order;
    for (unsigned i=0;i<34;++i) order.push_back(i);
    queue.opaque(order,false);
    require(queue.draws==std::vector<unsigned>{1,7,33},"stale draw mask");
    words={~0u,3u};
    queue.start(34,true);
    for (Point camera: std::array<Point,4>{{{-1,0,0},{630,0,0},{1260,0,0},{NAN,0,0}}})
        require(!filter.apply(camera,words,movers,queue.mask) && words[0]==~0u &&
                words[1]==3 && queue.mask[0],"cell boundary fallback");
    wall.corners[2][2]=.0625f;
    require(!v.make(wall,{0,0,300}),"nonplanar quad");
    wall.corners[2]={-100,-100,0};
    require(!v.make(wall,{0,0,300}),"concave quad");
}

int main(int argc,char** argv) try {
    require(argc==3,"usage: build-pvs LEVEL_DIRECTORY OUTPUT_DIRECTORY");
    test();
    fs::create_directories(argv[2]);
    for (std::string city:{"BE","BA","BO"}) {
        auto path=(fs::path(argv[1])/city/city).string();
        Table t;
        t.walls=walls(load(path+".col.xbx"),names(load(path+".qb")));
        t.bounds=spheres(load(path+".scn.xbx"));
        std::printf("%s ",city.c_str());
        generate(t);
        auto file=fs::path(argv[2])/(city+".mvis");
        std::ofstream out(file,std::ios::binary);
        out.exceptions(std::ios::failbit|std::ios::badbit);
        out.write(reinterpret_cast<const char*>(&t.header),sizeof(t.header));
        out.write(reinterpret_cast<const char*>(t.bounds.data()),t.bounds.size()*sizeof(Bounds));
        out.write(reinterpret_cast<const char*>(t.walls.data()),t.walls.size()*sizeof(Quad));
        out.write(reinterpret_cast<const char*>(t.bits.data()),t.bits.size()*4);
        out.close();
        Table check;
        auto f=std::fopen(file.c_str(),"rb");
        require(check.read(f) && check.bits==t.bits,"round trip");
        std::fclose(f);
        auto bytes=load(file);
        bytes.back()^=1;
        auto corrupt=std::tmpfile();
        require(corrupt && std::fwrite(bytes.data(),1,bytes.size(),corrupt)==bytes.size(),"test write");
        std::rewind(corrupt);
        require(!check.read(corrupt),"accepted corrupted table");
        std::fclose(corrupt);
    }
} catch(const std::exception& e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
