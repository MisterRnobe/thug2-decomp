// Offline experiment only. A sampled cubemap cannot prove continuous visibility.
#include "formats/scene_format.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
using namespace std;
namespace sf=scene_format;
using V=array<float,3>;
struct Mesh {vector<array<V,3>> tris; bool solid=false;};
constexpr int N=512;
int winding=0,limit=0;

float depth[6][N][N];
V eye;
V local(V p,int face){
    int z=face/2,x=(z+1)%3,y=(z+2)%3;
    return {p[x]-eye[x],p[y]-eye[y],(p[z]-eye[z])*(face%2?-1:1)};
}
int pixel(float x){return clamp(int(floor((clamp(x,-1.f,1.f)+1)*N/2)),0,N-1);}
void raster(const array<V,3>& tri,int f){
    V p[3];
    for(int i=0;i<3;i++){
        p[i]=local(tri[i],f);
        if(p[i][2]<10) return; // omit near-plane crossings
        for(int j=0;j<2;j++) p[i][j]=(p[i][j]/p[i][2]+1)*(N/2);
    }
    auto [a,b,c]=p;
    float ux=b[0]-a[0],uy=b[1]-a[1],vx=c[0]-a[0],vy=c[1]-a[1];
    float det=ux*vy-uy*vx;
    if(abs(det)<0.001f || det*winding*(f%2?-1:1)<0)return;
    if(limit && max({a[2],b[2],c[2]})>limit/.0254f)return;
    int x0=max(0,int(floor(min({a[0],b[0],c[0]})))),x1=min(N-1,int(max({a[0],b[0],c[0]})));
    int y0=max(0,int(floor(min({a[1],b[1],c[1]})))),y1=min(N-1,int(max({a[1],b[1],c[1]})));
    if(x0>x1)return;
    for(int y=y0;y<=y1;y++) for(int x=x0;x<=x1;x++){
        float dx=x+.5f-a[0],dy=y+.5f-a[1];
        float u=(dx*vy-dy*vx)/det,v=(dy*ux-dx*uy)/det;
        if(u>=0 && v>=0 && u+v<=1){
            float z=1/((1-u-v)/a[2]+u/b[2]+v/c[2]);
            depth[f][y][x]=min(depth[f][y][x],z);
        }
    }
}
// Require the entire projected rectangle of every triangle behind the blocker,
// on every intersected cube face. Include a pixel guard and a metre depth gap.
bool hidden(const array<V,3>& tri){
    bool tested=false;
    for(int f=0;f<6;f++){
        auto a=local(tri[0],f),b=local(tri[1],f),c=local(tri[2],f);
        if(max({a[2],b[2],c[2]})<=0)continue;
        bool outside=false;
        for(int j=0;j<2;j++) for(int s:{-1,1})
            outside|=a[j]*s>a[2]&&b[j]*s>b[2]&&c[j]*s>c[2];
        if(outside)continue;
        float z=min({a[2],b[2],c[2]})-40;
        if(z<=0)return false;
        int lo[2],hi[2];
        for(int j=0;j<2;j++){
            int i=pixel(a[j]/a[2]),k=pixel(b[j]/b[2]),l=pixel(c[j]/c[2]);
            lo[j]=max(0,min({i,k,l})-1);hi[j]=min(N-1,max({i,k,l})+1);
        }
        tested=true;
        for(int y=lo[1];y<=hi[1];y++)for(int x=lo[0];x<=hi[0];x++)
            if(depth[f][y][x]>=z)return false;
    }
    return tested;
}
int main(int argc,char** argv){
    if(argc!=4)return 1;
    winding=atoi(argv[2]);limit=atoi(argv[3]);
    ifstream file(argv[1],ios::binary);
    vector<uint8_t> data{istreambuf_iterator<char>(file),{}};
    if(data.empty())return 2;
    sf::MemoryStream in(data.data(),data.size());
    in.skip(sf::kHeaderSize);
    map<unsigned,sf::Material> materials;
    for(auto n=sf::take<uint32_t>(in);n;--n){
        sf::Material m{};
        if(!sf::read_material(in,&m))return 3;
        materials[m.checksum]=m;
    }
    vector<Mesh> meshes;
    for(auto n=sf::take<uint32_t>(in);n;--n){
        sf::Sector s{};
        if(!sf::read_sector(in,&s))return 4;
        for(unsigned i=0;i<s.mesh_count;i++){
            sf::SectorMesh mesh{};sf::MeshBody body;
            if(!sf::read_sector_mesh(in,&mesh)||!sf::read_mesh_body(in,&body))return 5;
            auto& out=meshes.emplace_back();
            auto& m=materials.at(mesh.material);
            if((s.flags&sf::kBillboard)||!body.scaled.empty()||body.stride<12||
               body.vertices.size()<size_t(body.stride)*body.vertex_count)continue;
            out.solid=m.pass_count && !m.sort_flag && !m.depth_bias && m.alpha_ref<=1 &&
                      (m.passes[0].blend_mode&0xffffff)==0;
            auto& idx=body.indices[0];
            for(size_t k=2;k<idx.size();k++){
                if(idx[k-2]==idx[k-1]||idx[k-1]==idx[k]||idx[k]==idx[k-2])continue;
                array<V,3> t;
                for(int j=0;j<3;j++){
                    if(idx[k-j]>=body.vertex_count)return 6;
                    memcpy(t[j].data(),body.vertices.data()+idx[k-j]*body.stride,12);
                }
                if(k%2)swap(t[0],t[1]);
                out.tris.push_back(t);
            }
        }
    }
    size_t count;
    if(!(cin>>count)||count!=meshes.size())return 7;
    vector<int> flags(count);
    for(auto& flag:flags)if(!(cin>>flag))return 8;
    while(cin>>eye[0]>>eye[1]>>eye[2]){
        for(auto& face:depth)for(auto& row:face)fill(begin(row),end(row),1e20f);
        for(size_t i=0;i<count;i++)if(flags[i]==2&&meshes[i].solid)
            for(auto& tri:meshes[i].tris)for(int f=0;f<6;f++)raster(tri,f);
        for(size_t i=0;i<count;i++){
            auto& t=meshes[i].tris;
            cout<<int(flags[i]&&!t.empty()&&all_of(t.begin(),t.end(),hidden));
        }
        cout<<'\n';
    }
}
