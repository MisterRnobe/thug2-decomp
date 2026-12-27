#pragma once
#include "render_mobile/boston.h"
#include "render_mobile/baked_texture.h"
#include "render_mobile/scene.h"
#include "gles_state.h"
#include "state_commands.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <memory>
#include <cmath>

namespace render::mobile::boston {
struct Binding {
    Scene::Entry entry{};
    const void* material{};
    unsigned bucket{};
    bool layered{};
    unsigned lod{};
};
struct Store {
    struct Pair {Scene::Entry entry; unsigned lod;};
    std::unordered_map<uint64_t,Pair> records;
    std::unique_ptr<gles::Image> image;
    bool attempted{};

    bool load(Scene& target) {
        std::unique_ptr<FILE,decltype(&fclose)> f(fopen("/Applications/THUG2.app/BO.world","rb"),fclose);
        Header h{};
        if(!f || fread(&h,sizeof h,1,f.get())!=1 || h.tag!=magic || h.dimension!=side ||
           !h.records || h.records>5000 || !h.vertices || h.vertices>260000) return false;
        std::vector<Record> rows(h.records);
        std::vector<Vertex> vertices(h.vertices);
        std::vector<uint8_t> pixels(side*side*4);
        if(fread(rows.data(),sizeof(Record),rows.size(),f.get())!=rows.size() ||
           fread(vertices.data(),sizeof(Vertex),vertices.size(),f.get())!=vertices.size() ||
           fread(pixels.data(),1,pixels.size(),f.get())!=pixels.size() || fgetc(f.get())!=EOF)return false;
        unsigned next=0;
        for(auto r:rows){
            if(r.first!=next||!r.count||r.count%3||r.lod%3||r.lod>=r.count||
               r.count+r.lod>Page::capacity||r.count+r.lod>h.vertices-next)return false;
            next+=r.count+r.lod;
        }
        if(next!=h.vertices || !SDL_GL_GetCurrentContext())return false;
        auto img=std::make_unique<gles::Image>();
        GLint old{};
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&old);
        glGenTextures(1,&img->texture);
        if(!img->texture)return false;
        glstate::bindTexture(GL_TEXTURE_2D,img->texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        img->set_wrap(GL_CLAMP_TO_EDGE,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,side,side,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        glstate::bindTexture(GL_TEXTURE_2D,old);
        if(glGetError()!=GL_NO_ERROR)return false;
        img->desc.width=img->desc.height=side;
        img->opaque=true;
        image=std::move(img);
        for(auto r:rows){
            Scene::Entry entry{};
            if(target.import_triangles(std::span<const Vertex>(vertices).subspan(r.first,r.count+r.lod),entry)){
                entry.range.count=r.count;
                records.emplace(r.key,Pair{entry,r.lod});
            }
        }
        SDL_Log("Boston world indexed %u charts %u vertices",unsigned(records.size()),h.vertices);
        return !records.empty();
    }
};
inline Store store;
Binding bind(const MeshRef& mesh);
bool draw(const MeshRef& mesh,const Binding& b);
}
