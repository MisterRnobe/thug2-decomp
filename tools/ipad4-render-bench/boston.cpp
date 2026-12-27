// Boston diagnostic: compile opaque triangle strips and their texture layers
// into independent triangle charts, retaining original visibility boundaries.
#include "render_mobile/boston.h"
#include "bo-images.h"
#include "boston-lod.h"
using namespace render::mobile::boston;
struct Corner { mobile::Vertex v; float uv[4][2]; };
struct Face { Corner c[3]; const sf::Material* mat; };
struct Builder {
    Images images;
    std::unordered_set<uint64_t> seen;
    std::vector<Record> records;
    std::vector<Face> faces;
    unsigned layered{},total{};
    void add(const sf::Sector& s,const sf::SectorMesh& mesh,const sf::MeshBody& body,const sf::Material& m){
        ++total;
        if(!m.pass_count||m.pass_count>4||m.depth_bias||m.alpha_ref>1||m.sort_flag||
           (m.passes[0].blend_mode&0xffffff)||(m.passes[0].flags&0x50)||(mesh.flags&0x104)||
           (s.flags&sf::kBillboard)||body.vertex_buffer_count!=1||body.level_count!=1||
           body.has_vertex_bytes||!body.scaled.empty()||(body.vertex_types[0]&14)!=kFvfXyz) return;
        for(unsigned j=0;j<m.pass_count;++j){
            auto& p=m.passes[j];
            if(p.flags&(1|2|8|0x400|0x800)||!images.contains(p.texture)||(p.blend_mode&0xffffff)>13)return;
        }
        if(m.alpha_ref){
            const auto& img=images.at(m.passes[0].texture);
            if(!(m.passes[0].flags&0x1000)||std::any_of(img.texels.begin(),img.texels.end(),[](auto p){return p[3]!=255;}))return;
        }
        auto attr=rt::vertex_attributes(body.vertex_types[0]);
        mobile::MeshView v{body.vertices,body.indices[0],body.vertex_count,body.stride,attr.colour,attr.uv};
        if(!v.count||v.stride<12||v.count>v.bytes.size()/v.stride||v.colour>v.stride-4||
           attr.uv_sets<m.pass_count||v.stride<8*m.pass_count||v.uv>v.stride-8*m.pass_count)return;
        std::vector<Corner> corners(v.count);
        for(unsigned i=0;i<v.count;++i){
            auto p=v.bytes.data()+i*v.stride;
            auto& out=corners[i];
            std::memcpy(out.v.position,p,12);
            std::memcpy(&out.v.bgra,p+v.colour,4);
            std::memcpy(out.uv,p+v.uv,8*m.pass_count);
            for(auto& uv:out.uv)for(float t:uv)if(!std::isfinite(t))return;
        }
        auto key=mobile::bake::fingerprint(v,m.checksum,m.pass_count);
        if(!seen.insert(key).second)return;
        unsigned first=faces.size();
        for(size_t i=2;i<v.strip.size();i++){
            auto a=v.strip[i-2],b=v.strip[i-1],c=v.strip[i];
            if(a==b||b==c||a==c)continue;
            if(i%2)std::swap(a,b);
            faces.push_back({{corners.at(a),corners.at(b),corners.at(c)},&m});
        }
        if(faces.size()>first){
            if(3*(faces.size()-first)>65535) throw std::runtime_error("mesh exceeds page");
            records.push_back({key,3*first,uint16_t(3*(faces.size()-first)),0});
            layered+=m.pass_count>1;
        }
    }
    void save(const char* path){
        if(faces.empty())throw std::runtime_error("no candidates");
        const int stride=side/int(std::ceil(std::sqrt(faces.size())));
        if(stride<6)throw std::runtime_error("atlas full");
        std::vector<Pixel> atlas(side*side);
        std::vector<mobile::Vertex> verts;
        for(unsigned i=0;i<faces.size();++i){
            const auto& f=faces[i];
            const auto& m=*f.mat;
            const int x=i%(side/stride)*stride,y=i/(side/stride)*stride;
            for(int j=0;j<3;j++){
                auto v=f.c[j].v;
                v.uv[0]=(x+1.5f+(j==1?stride-3:0))/side;
                v.uv[1]=(y+1.5f+(j==2?stride-3:0))/side;
                verts.push_back(v);
            }
            for(int t=0;t<stride;t++)for(int s=0;s<stride;s++){
                // Extend the chart across its gutter, including the diagonal.
                double u=std::max(0,s-1)/double(stride-3),v=std::max(0,t-1)/double(stride-3);
                double k=std::max(1.,u+v);u/=k;v/=k;
                auto interp=[&](double a,double b,double c){return a*(1-u-v)+b*u+c*v;};
                auto a=interp(f.c[0].v.bgra>>24,f.c[1].v.bgra>>24,f.c[2].v.bgra>>24);
                auto rgb=bake_pixels::combine(m,a/255.,[&](unsigned j){
                    auto coord=[&](int dim){return interp(f.c[0].uv[j][dim],f.c[1].uv[j][dim],f.c[2].uv[j][dim]);};
                    return bake_pixels::sample(images.at(m.passes[j].texture),m.passes[j],coord(0),coord(1));
                });
                auto& pixel=atlas[(t+y)*side+x+s];
                for(int c=0;c<3;c++)pixel[c]=uint8_t(std::lround(255*std::clamp(rgb[c]*.5,0.,1.)));
                pixel[3]=255;
            }
        }
        std::vector<mobile::Vertex> packed;
        unsigned reduced=0,saved=0;
        for(auto& r:records){
            auto original=std::span<const mobile::Vertex>(verts).subspan(r.first,r.count);
            auto lod=boston_lod::simplify(original,8.f);
            r.first=packed.size();
            r.lod=lod.size();
            packed.insert(packed.end(),original.begin(),original.end());
            if(!lod.empty()){
                ++reduced;
                saved+=(r.count-r.lod)/3;
                packed.insert(packed.end(),lod.begin(),lod.end());
            }
        }
        verts.swap(packed);
        std::cout<<reduced<<" meshes reduced, "<<saved<<" triangles saved, "<<verts.size()<<" packed vertices\n";
        Header h{magic,unsigned(records.size()),unsigned(verts.size()),side};
        std::ofstream out(path,std::ios::binary);
        out.exceptions(std::ios::badbit|std::ios::failbit);
        out.write(reinterpret_cast<char*>(&h),sizeof h);
        auto write=[&](auto& a){out.write(reinterpret_cast<const char*>(a.data()),a.size()*sizeof(a[0]));};
        write(records); write(verts); write(atlas);out.close();
        std::cout<<records.size()<<"/"<<total<<" meshes, "<<layered<<" layered, "<<faces.size()<<" faces, "<<stride<<"px tiles\n";
    }
};
int main(int argc,char** argv){
    if(argc!=3)return 1;
    auto path=std::string(argv[1])+"/BO.scn.xbx";
    Builder baker;
    baker.images=dictionary(std::string(argv[1])+"/BO.tex.xbx");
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
            baker.add(s,mesh,body,m);
        }
    }
    if(!in.ok()) throw std::runtime_error("truncated scene");
    baker.save(argv[2]);
}
