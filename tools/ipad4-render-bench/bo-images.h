#pragma once
#include "render_mobile/baked_texture.h"
#include "engine/gfx/rt_vertex_attributes.h"
#include "engine/gfx/gpu.h"
#include "formats/texture_format.h"
#include "bake_pixels.h"
#include <fstream>
#include <unordered_map>
#include <unordered_set>
#include <iostream>
#include <cstring>
#include <stdexcept>
using namespace render;
namespace sf=scene_format;
using Pixel=std::array<uint8_t,4>;
using Images=std::unordered_map<unsigned,texel::Image>;
static std::vector<uint8_t> load(const std::string& path){
    std::ifstream f(path,std::ios::binary);
    if(!f) throw std::runtime_error(path);
    return {std::istreambuf_iterator<char>(f),{}};
}
static Images dictionary(const std::string& path){
    auto bytes=load(path);
    util::ByteReader r(bytes);
    texture_format::DictionaryHeader dict;
    if(!texture_format::read_dictionary_header(r,&dict)) throw std::runtime_error("dictionary");
    Images images;
    for(int i=0;i<dict.count;i++){
        texture_format::TextureHeader h;
        if(!texture_format::read_texture_header(r,&h)||!r.skip(h.palette_size)) throw std::runtime_error("texture");
        for(unsigned j=0;j<h.levels;j++){
            const uint8_t* src; uint32_t size;
            if(!texture_format::read_level(r,&src,&size)) throw std::runtime_error("level");
            if(j || (h.compression!=1 && h.compression!=2 && h.compression!=5)) continue;
            auto format=h.compression==5?gpu_value::kFormatDxt5:gpu_value::kFormatDxt1;
            if(!texel::decode(format,h.width,h.height,{src,size},((h.width+3)/4)*(h.compression==5?16:8),&images[h.checksum]))
                throw std::runtime_error("decode");
        }
    }
    return images;
}
