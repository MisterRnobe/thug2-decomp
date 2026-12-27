// Orthographic projections of original BO sector geometry, generated on Mac.
#include "platform/facade.h"
#include "platform/far.h"
#include "bo-images.h"
#include "engine/gfx/rt_vertex_attributes.h"
#include <map>
#include <cstring>
#include <iostream>
using namespace island::facade;
struct Vertex {float p[3]; uint32_t colour; float uv[4][2];};
struct Triangle {Vertex v[3]; const sf::Material* m;};
struct Building {Sector s{};std::vector<Triangle> triangles;};
using Buildings=std::map<unsigned,Building>;

static void pack(Buildings& buildings,int side,bool sparse=false) {
    std::vector<Tile*> tiles;
    for(auto& [id,b]:buildings)for(auto& t:b.s.face)if(!sparse || t.w)tiles.push_back(&t);
    for(double scale=side/10000.;scale>.0001;scale*=.95){
        for(auto& [id,b]:buildings)for(int f=0;f<6;f++){
            auto extent=[&](unsigned axis){return std::clamp(int(std::ceil(scale*(b.s.hi[axis]-b.s.lo[axis]))),6,side/8);};
            auto& t=b.s.face[f];
            if(sparse && !t.w)continue;
            t.w=extent(axes[f/2][0]);
            t.h=extent(axes[f/2][1]);
        }
        std::stable_sort(tiles.begin(),tiles.end(),[](auto a,auto b){return a->h>b->h;});
        int x=0,y=0,h=0;
        for(auto t:tiles){
            if(x+t->w+4>side){x=0;y+=h;h=0;}
            t->x=x+2;t->y=y+2;
            h=std::max(h,t->h+4);
            x+=t->w+4;
        }
        if(y+h<=side)return;
    }
    throw std::runtime_error("atlas overflow");
}

static bool bake(const Building& b,int f,const Images& images,int side,std::vector<Pixel>& pixels){
    auto [x,y,w,h]=b.s.face[f];
    auto [u,v,z]=axes[f/2];
    std::vector<float> depth(w*h,-INFINITY);
    std::vector<int> valid;
    auto at=[&](int i)->Pixel&{return pixels[(y+i/w)*side+x+i%w];};
    for(auto& tri:b.triangles){
        auto project=[&](int i,int axis,int n){
            return (tri.v[i].p[axis]-b.s.lo[axis])*n/std::max(b.s.hi[axis]-b.s.lo[axis],.001f);
        };
        float a=project(0,u,w),c=project(1,u,w),e=project(2,u,w);
        float d=project(0,v,h),g=project(1,v,h),k=project(2,v,h);
        float det=(c-a)*(k-d)-(e-a)*(g-d);
        if(std::abs(det)<1e-5f)continue;
        for(int j=std::max(0,int(std::min({d,g,k})));j<std::min(float(h),std::max({d,g,k}));j++)
        for(int i=std::max(0,int(std::min({a,c,e})));i<std::min(float(w),std::max({a,c,e}));i++){
            float s=((i+.5f-a)*(k-d)-(j+.5f-d)*(e-a))/det;
            float t=((j+.5f-d)*(c-a)-(i+.5f-a)*(g-d))/det;
            if(s<0||t<0||s+t>1.00001f)continue;
            auto interp=[&](auto fn){return (1-s-t)*fn(tri.v[0])+s*fn(tri.v[1])+t*fn(tri.v[2]);};
            int ix=j*w+i;
            float distance=(f%2?1.f:-1.f)*interp([&](auto& p){return p.p[z];});
            if(distance<depth[ix])continue;
            auto colour=[&](int shift){return interp([&](auto& p){return float((p.colour>>shift)&255);})/255.;};
            auto& mat=*tri.m;
            auto rgb=bake_pixels::combine(mat,colour(24),[&](unsigned layer){
                auto coord=[&](int axis){return interp([&](auto& p){return p.uv[layer][axis];});};
                auto& pass=mat.passes[layer];
                return bake_pixels::sample(images.at(pass.texture),pass,coord(0),coord(1));
            });
            if(rgb[3]*255<mat.alpha_ref)continue;
            if(!std::isfinite(depth[ix]))valid.push_back(ix);
            depth[ix]=distance;
            for(int ch=0;ch<3;ch++)at(ix)[ch]=std::lround(255*std::clamp(2*rgb[ch]*colour(16-8*ch),0.,1.));
            at(ix)[3]=255;
        }
    }
    // Solid boxes: fill uncovered pixels from the closest covered texel.
    for(size_t n=0;n<valid.size();n++){
        int i=valid[n];
        auto fill=[&](int j){
            if(!std::isfinite(depth[j])){
                at(j)=at(i); depth[j]=0; valid.push_back(j);
            }
        };
        if(i%w)fill(i-1);
        if(i%w+1<w)fill(i+1);
        if(i>=w)fill(i-w);
        if(i+w<w*h)fill(i+w);
    }
    for(int j=-2;j<h+2;j++)for(int i=-2;i<w+2;i++)
        pixels[(y+j)*side+x+i]=at(std::clamp(j,0,h-1)*w+std::clamp(i,0,w-1));
    return !valid.empty();
}

#include "relief-bake.h"

int main(int argc,char** argv){
    if(argc<5 || argc>7)return 1;
    int side=std::stoi(argv[4]);
    if(side!=1024 && side!=2048) return 2;
    std::string dir=argv[1];
    auto images=dictionary(dir+"/BO.tex.xbx");
    auto bytes=load(dir+"/BO.scn.xbx");
    std::ifstream rows(argv[2],std::ios::binary);
    sf::MemoryStream in(bytes.data(),bytes.size());
    in.skip(sf::kHeaderSize);
    std::map<unsigned,sf::Material> materials;
    for(auto n=sf::take<uint32_t>(in);n;--n){
        sf::Material m{};
        if(!sf::read_material(in,&m))throw std::runtime_error("material");
        materials[m.checksum]=std::move(m);
    }
    Buildings buildings,parts;
    unsigned nextId=0;
    unsigned skipped=0,accepted=0;
    for(auto n=sf::take<uint32_t>(in);n;--n){
        sf::Sector s{};
        if(!sf::read_sector(in,&s))throw std::runtime_error("sector");
        for(unsigned j=0;j<s.mesh_count;j++){
            sf::SectorMesh mesh{};
            sf::MeshBody body;
            island::far::Row row{};
            if(!sf::read_sector_mesh(in,&mesh)||!sf::read_mesh_body(in,&body)||
               !rows.read((char*)&row,sizeof row)||s.checksum!=row.sector||mesh.material!=row.material)
                throw std::runtime_error("mesh mismatch");
            const unsigned id=nextId++;
            if(row.group<island::far::office)continue;
            auto [it,first]=buildings.try_emplace(s.checksum);
            auto& b=it->second;
            b.s.id=s.checksum;
            for(int i=0;i<3;i++){
                b.s.lo[i]=first?mesh.min[i]:std::min(b.s.lo[i],mesh.min[i]);
                b.s.hi[i]=first?mesh.max[i]:std::max(b.s.hi[i],mesh.max[i]);
            }
            auto& m=materials.at(mesh.material);
            auto attr=rt::vertex_attributes(body.vertex_types[0]);
            bool ok=m.pass_count && m.pass_count<=4 && attr.uv_sets>=m.pass_count && body.stride>=12 &&
                attr.colour+4<=body.stride && attr.uv+8*m.pass_count<=body.stride &&
                body.vertex_count<=body.vertices.size()/body.stride;
            for(unsigned l=0;l<m.pass_count;l++)ok &= images.contains(m.passes[l].texture);
            if(!ok){++skipped;continue;}
            std::vector<Vertex> vv(body.vertex_count);
            for(unsigned i=0;i<vv.size();i++){
                auto p=body.vertices.data()+body.stride*i;
                std::memcpy(vv[i].p,p,12);
                std::memcpy(&vv[i].colour,p+attr.colour,4);
                std::memcpy(vv[i].uv,p+attr.uv,8*m.pass_count);
            }
            auto& idx=body.indices[0];
            const auto start=b.triangles.size();
            for(unsigned i=2;i<idx.size();i++)b.triangles.push_back({{vv.at(idx[i-2]),vv.at(idx[i-1]),vv.at(idx[i])},&m});
            if(argc>=6){
                auto& part=parts[id];
                part.s.id=id;
                std::copy_n(mesh.min.data(),3,part.s.lo);
                std::copy_n(mesh.max.data(),3,part.s.hi);
                part.triangles.assign(b.triangles.begin()+start,b.triangles.end());
            }
            ++accepted;
        }
    }
    if(!in.ok()||rows.peek()!=EOF||buildings.empty())throw std::runtime_error("scene mismatch");
    if(argc>=6)relief_bake::save(parts,images,side,argv[5]);
    if(argc==7)relief_bake::save(parts,images,side,argv[6],true);
    pack(buildings,side);
    std::vector<Pixel> pixels(side*side,{133,128,120,255});
    std::ofstream out(argv[3],std::ios::binary);
    out.exceptions(std::ios::badbit|std::ios::failbit);
    Header header{magic,unsigned(side),unsigned(buildings.size())};
    out.write((char*)&header,sizeof header);
    unsigned baked=0;
    for(auto& [id,b]:buildings){
        bool covered[6]{};
        unsigned sums[3]{},count=0;
        for(int f=0;f<6;f++){
            covered[f]=bake(b,f,images,side,pixels);
            if(!covered[f])continue;
            ++baked;
            auto [x,y,w,h]=b.s.face[f];
            for(int j=y;j<y+h;j++)for(int i=x;i<x+w;i++){
                for(int c=0;c<3;c++)sums[c]+=pixels[j*side+i][c];
                ++count;
            }
        }
        if(count)for(int f=0;f<6;f++)if(!covered[f]){
            auto [x,y,w,h]=b.s.face[f];
            for(int j=y-2;j<y+h+2;j++)for(int i=x-2;i<x+w+2;i++)
                for(int c=0;c<3;c++)pixels[j*side+i][c]=sums[c]/count;
        }
        out.write((char*)&b.s,sizeof b.s);
    }
    out.write((char*)pixels.data(),pixels.size()*sizeof(Pixel));
    out.close();
    std::cout<<accepted<<" meshes, "<<skipped<<" skipped, "<<baked<<"/"<<6*buildings.size()<<" projections, "<<side<<"px atlas\n";
}
