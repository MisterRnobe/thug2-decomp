#include "engine/gfx/texel_decode.h"
#include "render_mobile/pvrtc_key.h"
#include <algorithm>
#include <cstring>

// The packer and device must agree on both the DXT layout and the lookup key.
extern "C" uint64_t unpackOpaque(unsigned side, unsigned format, const uint8_t* src, unsigned size, void* dst)
{
    const std::span<const uint8_t> data(src,size);
    render::texel::Image rgba;
    if (!render::texel::decode(format,side,side,data,size/(side/4),&rgba) ||
        rgba.texels.size()!=side*side ||
        !std::all_of(rgba.texels.begin(),rgba.texels.end(),[](auto p){return p[3]==255;}))
        return 0;
    std::memcpy(dst,rgba.texels.data(),side*side*4);
    return render::mobile::pvrtcKey(format,side,data);
}
