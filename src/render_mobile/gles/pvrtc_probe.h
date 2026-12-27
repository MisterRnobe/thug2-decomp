#pragma once
#include "render_mobile/pvrtc_key.h"
#include <OpenGLES/ES2/glext.h>
#include <mach-o/getsect.h>
#include <mach-o/ldsyms.h>
#include <cstring>
#include <unordered_map>

namespace render::gles::pvrtc {
struct Entry {
    unsigned side;
    const uint8_t* data;
};
struct Pack {
    std::unordered_map<uint64_t, Entry> entries;
    Pack()
    {
        if (!SDL_GL_ExtensionSupported("GL_IMG_texture_compression_pvrtc")) return;
        unsigned long left = 0;
        auto p = getsectiondata(&_mh_execute_header,"__TEXT","__pvrtc",&left);
        if (!p) return;
        while (left) {
            uint64_t key;
            uint32_t side, size;
            if (left<16) { entries.clear(); return; }
            std::memcpy(&key,p,8);
            std::memcpy(&side,p+8,4);
            std::memcpy(&size,p+12,4);
            if (side<8 || side>1024 || (side&(side-1)) || size!=side*side/2 || size>left-16 ||
                !entries.emplace(key,Entry{side,p+16}).second) {
                entries.clear();
                return;
            }
            p += 16+size;
            left -= 16+size;
        }
    }
};
inline uint64_t pixels{}, worldPixels{};
inline unsigned uploads{}, errors{};
inline bool upload(unsigned side, unsigned format, std::span<const uint8_t> bytes)
{
    static const Pack pack;
    if (pack.entries.empty()) return false;
    const auto it = pack.entries.find(mobile::pvrtcKey(format,side,bytes));
    if (it==pack.entries.end() || it->second.side!=side) return false;
    glCompressedTexImage2D(GL_TEXTURE_2D,0,GL_COMPRESSED_RGB_PVRTC_4BPPV1_IMG,
                           side,side,0,side*side/2,it->second.data);
    if (const auto error = glGetError()) {
        ++errors;
        SDL_Log("pvrtc upload failed GL=%x",error);
        return false;
    }
    ++uploads;
    pixels += side*side;
    return true;
}
}
