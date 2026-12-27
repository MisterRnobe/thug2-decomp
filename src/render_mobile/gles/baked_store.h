#pragma once
#include "atlas_probe.h"
#include "render_mobile/baked_texture.h"
#include "gles_state.h"
#include "state_commands.h"
#include "layers.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace render::mobile::bake {
class Store {
    struct Asset {
        Header header{};
        long offset{};
        std::unique_ptr<gles::Image> image;
    };
    struct Binding {
        Asset* asset;
        Layers layers;
    };
    std::unordered_map<uint64_t, Asset> assets;
    std::unordered_map<const void*, Binding> bindings;
    std::unique_ptr<FILE, decltype(&std::fclose)> file{nullptr, &std::fclose};
    bool attempted{};
    unsigned bytes{};

    bool index()
    {
        file.reset(std::fopen("/Applications/THUG2.app/thug2-" IPAD_BAKE_CITY ".bin", "rb"));
        auto f = file.get();
        if (!f || std::fseek(f, 0, SEEK_END)) return false;
        long end = std::ftell(f);
        if (end < 4 || end > 64*1024*1024 || std::fseek(f, 0, SEEK_SET)) return false;
        uint32_t version{};
        if (!std::fread(&version,4,1,f) || version != magic) return false;
        for (long pos = 4; pos < end;) {
            Header h{};
            if (!std::fread(&h,sizeof(h),1,f) || !h.width || !h.height || h.width > 512 || h.height > 512 ||
                !std::isfinite(h.su) || !std::isfinite(h.sv) || !std::isfinite(h.bu) ||
                !std::isfinite(h.bv) || !std::isfinite(h.gain) || h.gain <= 0) return false;
            pos += sizeof(h);
            if (assets.size() >= 4096) return false;
            assets.try_emplace(h.key, Asset{h,pos,{}});
            pos += h.width*h.height*4;
            if (pos > end || std::fseek(f,pos,SEEK_SET)) return false;
        }
        return true;
    }

    bool upload(Asset& asset)
    {
        auto& h = asset.header;
        std::vector<uint8_t> data(h.width*h.height*4);
        if (std::fseek(file.get(),asset.offset,SEEK_SET) ||
            !std::fread(data.data(),data.size(),1,file.get()) || !SDL_GL_GetCurrentContext()) return false;
        auto img = std::make_unique<gles::Image>();
        GLint previous{};
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
        glGenTextures(1,&img->texture);
        if (!img->texture) return false;
        glstate::bindTexture(GL_TEXTURE_2D,img->texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        img->set_wrap(GL_CLAMP_TO_EDGE,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,h.width,h.height,0,GL_RGBA,GL_UNSIGNED_BYTE,data.data());
        glstate::bindTexture(GL_TEXTURE_2D,previous);
        if (auto error = glGetError()) {
            SDL_Log("baked upload GL=%x",unsigned(error));
            return false;
        }
        img->desc.width = h.width;
        img->desc.height = h.height;
        bytes += data.size();
#ifdef IPAD_ATLAS_PROBE
        atlas::probe.add(reinterpret_cast<uintptr_t>(img.get()),h.width,h.height);
#endif
        asset.image = std::move(img);
        return true;
    }

public:
    bool prepare(const void* mesh, unsigned material, unsigned passes, const Layers& layers,
                 MeshView& v, std::vector<uint8_t>& scratch)
    {
        if (!attempted) {
            attempted = true;
            if (!index()) assets.clear();
            SDL_Log("baked index=%u",unsigned(assets.size()));
        }
        if (v.stride < 12 || v.uv + passes*8 > v.stride || v.colour+4 > v.stride ||
            v.count > v.bytes.size()/v.stride) return false;
        auto it = assets.find(fingerprint(v, material, passes));
        if (it == assets.end()) return false;
        auto& a = it->second;
        auto& h = a.header;
        if (layers[0].surface.alphaRef != h.alphaRef || layers[0].surface.textureAlpha != h.textureAlpha ||
            (!a.image && !upload(a))) return false;
        scratch.assign(v.bytes.data(),v.bytes.data()+v.count*v.stride);
        for (unsigned i = 0; i < v.count; ++i) {
            auto p = scratch.data()+v.stride*i+v.uv;
            float uv[2];
            std::memcpy(uv,p,8);
            uv[0] = uv[0]*h.su+h.bu;
            uv[1] = uv[1]*h.sv+h.bv;
            std::memcpy(p,uv,8);
        }
        v.bytes = scratch;
        bindings[mesh] = {&a,layers};
        return true;
    }

    bool apply(const void* mesh, const Layers& layers, Material& m) const
    {
        auto it = bindings.find(mesh);
        if (it == bindings.end() || it->second.layers != layers) return false;
        auto& a = *it->second.asset;
        m.texture = reinterpret_cast<uintptr_t>(a.image.get());
        m.repeatU = m.repeatV = false;
        m.tint[0] = m.tint[1] = m.tint[2] = .5f*a.header.gain;
        return true;
    }
    void report() const { SDL_Log("baked bindings=%u bytes=%u",unsigned(bindings.size()),bytes); }
};
inline Store store;
}
