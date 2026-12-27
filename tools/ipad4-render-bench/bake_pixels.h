#pragma once
// CPU reference for render_mobile/gles/layer_shader.h. The output stores
// pre-light RGB / gain and the raw alpha of the base image. A single-pass
// consumer must use tint=gain/2 and preserve textureAlpha and alphaRef.
#include "engine/gfx/texel_decode.h"
#include "formats/scene_format.h"
#include <algorithm>
#include <cmath>

namespace bake_pixels {
using Pixel = std::array<double,4>;
inline Pixel sample(const render::texel::Image& im, const scene_format::MaterialPass& p,
                    double u, double v)
{
    auto axis = [](double x, int n, bool clamp) {
        x = clamp ? std::clamp(x,0.,1.) : x-std::floor(x);
        const double t = x*n-.5;
        int a = int(std::floor(t));
        auto index = [&](int i){return clamp ? std::clamp(i,0,n-1) : (i+n)%n;};
        struct Axis {int a,b; double f;};
        return Axis{index(a),index(a+1),t-a};
    };
    auto x=axis(u,im.width,p.address_u!=0), y=axis(v,im.height,p.address_v!=0);
    Pixel result;
    for (unsigned i=0;i<4;++i) {
        auto row = [&](int r) {
            return im.texels[r*im.width+x.a][i]*(1-x.f)+im.texels[r*im.width+x.b][i]*x.f;
        };
        result[i] = (row(y.a)*(1-y.f)+row(y.b)*y.f)/255.;
    }
    return result;
}

template<class Source>
Pixel combine(const scene_format::Material& m, double vertexAlpha, Source source)
{
    Pixel rgb{};
    double a=0;
    for (unsigned i=0;i<m.pass_count;++i) {
        const auto& pass=m.passes[i];
        const auto mode=pass.blend_mode & 0xffffff;
        const double fixed=pass.fixed_alpha/128.;
        const auto t=source(i);
        if (!i) rgb[3]=t[3];
        if (!i || (mode!=12 && mode!=13))
            a=t[3]*((pass.flags & 0x1000) ? 1. : 2*vertexAlpha);
        if (i && mode==5) a=std::clamp(a,0.,1.);
        for (int c=0;c<3;++c) {
            const double p=2*pass.color[c]*t[c];
            auto& x=rgb[c];
            if (!i) { x=p; continue; }
            switch(mode) {
            case 1: x+=p*a; break;
            case 2: x+=p*fixed; break;
            case 3: x-=p*a; break;
            case 4: x-=p*fixed; break;
            case 5: case 12: x=x*(1-a)+p*a; break;
            case 6: x=x*(1-fixed)+p*fixed; break;
            case 7: x*=a; break;
            case 8: x*=fixed; break;
            case 9: x*=1+a; break;
            case 10: x*=1+fixed; break;
            case 13: x=p*(1-a)+x*a; break;
            }
        }
    }
    return rgb;
}
}
