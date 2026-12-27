#pragma once
#include "render_mobile/world_atlas.h"
#include "render_mobile/scene.h"
#include "gles_state.h"
#include "gpu_metal/metal_formats.h"
#include "engine/gfx/texel_decode.h"
#include <SDL3/SDL.h>
#include <deque>
#include <map>
#include <tuple>

namespace render::mobile::world_atlas {
struct Sheet {
    bool repeated{};
    Layout layout;
    gles::Image image;
    Sheet() {
        image.desc.width = image.desc.height = side;
        image.desc.format = gpu_value::kFormatA8R8G8B8;
        image.levels.resize(1);
        image.levels[0].bytes.resize(side*side*4);
    }
};
struct Tile {
    Sheet* sheet;
    Rect rect;
    std::shared_ptr<gles::Image> source;
    unsigned version;
};
struct Binding {
    Scene::Entry entry;
    Tile* tile;
    bool repeatU, repeatV;
};
class Store {
    std::deque<Sheet> sheets;
    std::map<std::tuple<uintptr_t,bool,bool,int,int>,Tile> tiles;
    std::deque<Binding> bindings;
    Tile* tile(const std::shared_ptr<gles::Image>& src, bool u, bool v,int nx,int ny) {
        const auto key = std::make_tuple(reinterpret_cast<uintptr_t>(src.get()),u,v,nx,ny);
        if (auto it=tiles.find(key); it!=tiles.end()) return &it->second;
        const auto& d=src->desc;
        const int w=d.width, h=d.height;
        texel::Image rgba;
        const auto fmt=metal::format_layout(d.format);
        if (!texel::decode(d.format,w,h,src->levels[0].bytes,
                           metal::blocks(w,fmt)*fmt.source_bytes,&rgba)) return nullptr;
        Rect rect;
        Sheet* dst=nullptr;
        // Preserve the two sheets used by Boston's single-period tiles.
        // Otherwise large repeated patches evict most of that coverage.
        const bool repeated=nx>1 || ny>1;
        unsigned matching=0;
        for (auto& sheet : sheets) {
            if (sheet.repeated!=repeated) continue;
            ++matching;
            if (sheet.layout.place(w*nx,h*ny,rect)) { dst=&sheet; break; }
        }
        if (!dst) {
            if (matching>=2) return nullptr;
            dst=&sheets.emplace_back();
            dst->repeated=repeated;
            if (!dst->layout.place(w*nx,h*ny,rect)) return nullptr;
        }
        auto& bytes=dst->image.levels[0].bytes;
        for (int y=-pad;y<h*ny+pad;++y) for (int x=-pad;x<w*nx+pad;++x) {
            const auto& p=rgba.texels[border(y,h,v)*w+border(x,w,u)];
            auto* out=bytes.data()+4*((rect.y+y)*side+rect.x+x);
            out[0]=p[2]; out[1]=p[1]; out[2]=p[0]; out[3]=p[3];
        }
        dst->image.dirty=true;
        return &tiles.emplace(key,Tile{dst,rect,src,src->atlasVersion}).first->second;
    }
public:
    void prepare(Scene& scene,const Scene::Entry* entry,const MeshView& m,const Material& mat,
                 const std::shared_ptr<gles::Image>& src) {
        if (!entry || !src || entry->atlasBinding || src->levels.empty() ||
            src->levels[0].locked || src->levels[0].gpu_modified || src->framebuffer) return;
        const auto& d=src->desc;
        if (!d.width || !d.height || d.width>512 || d.height>512 ||
            (d.usage & (gpu_value::kUsageDynamic|gpu_value::kUsageRenderTarget))) return;
        bool pot=!(d.width&(d.width-1)) && !(d.height&(d.height-1));
        bool u=pot && mat.repeatU, v=pot && mat.repeatV;
        float lo[2]={1e30f,1e30f},hi[2]={-1e30f,-1e30f},base[2];
        // The regular entry has already validated stride, UV offset and indices.
        for (unsigned i=0;i<m.count;++i) {
            float uv[2];
            std::memcpy(uv,m.bytes.data()+i*m.stride+m.uv,8);
            for (int k=0;k<2;++k) {
                if (!std::isfinite(uv[k])) return;
                lo[k]=std::min(lo[k],uv[k]); hi[k]=std::max(hi[k],uv[k]);
            }
        }
        const int nx=periods(lo[0],hi[0],d.width,u,base[0]);
        const int ny=periods(lo[1],hi[1],d.height,v,base[1]);
        if (!nx || !ny || d.width*nx>512 || d.height*ny>512) return;
        auto* t=tile(src,u,v,nx,ny);
        if (!t) return;
        Scene::Entry mapped{};
        auto vertices=scene.append_atlas(m,entry->source,mapped);
        if (vertices.empty()) return;
        for (auto& vertex : vertices) {
            vertex.uv[0]=(t->rect.x+(vertex.uv[0]-base[0])*d.width)/side;
            vertex.uv[1]=(t->rect.y+(vertex.uv[1]-base[1])*d.height)/side;
        }
        bindings.push_back({mapped,t,mat.repeatU,mat.repeatV});
        entry->atlasBinding=&bindings.back();
        entry->atlasKey=reinterpret_cast<uintptr_t>(&t->sheet->image);
    }
    const Scene::Entry& select(const Scene::Entry& original,Material& m) const {
        ++counts.candidates;
        if (!enabled) return original;
        if (!original.atlasBinding) return original;
        const auto& b=*original.atlasBinding;
        const auto& t=*b.tile;
        if (b.entry.source!=original.source || m.texture!=reinterpret_cast<uintptr_t>(t.source.get()) ||
            t.version!=t.source->atlasVersion || t.source->levels[0].locked || t.source->levels[0].gpu_modified ||
            m.repeatU!=b.repeatU || m.repeatV!=b.repeatV) return original;
        ++counts.mapped;
        m.texture=reinterpret_cast<uintptr_t>(&t.sheet->image);
        m.repeatU=m.repeatV=false;
        return b.entry;
    }
    void report() const {
        SDL_Log("worldatlas built %u %u %u",unsigned(sheets.size()),unsigned(tiles.size()),unsigned(bindings.size()));
    }
};
inline Store store;
}
