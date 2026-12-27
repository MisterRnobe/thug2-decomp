#include "platform/directional_pvs.h"
#include <cassert>
#include <numeric>
#include <iostream>
using namespace island::yaw_pvs;
struct Camera {double position[3]; float backward[3];};
struct Candidates {std::array<uint32_t,92> words,movers{};};
int main(int argc,char**argv){
    assert(argc==2);
    std::string root=std::string(argv[1])+"/";
    assert(load(root.c_str(),2942));
    std::vector<int> dest(2938);
    std::iota(dest.begin(),dest.end(),0);
    remap(dest);
    unsigned tested=0;
    for(auto& s:regions){
        row=s.key/33;
        int n=s.div;
        int heading=s.key%33;
        if(heading==32)continue;
        double a=heading*6.28318530718/32;
        for(int i=0;i<n*n*n;i++){
            Camera c{{(-6+(i%n+.5)/n)*2/.0254,(16+((i/n)%n+.5)/n)/.0254,(-67+(i/(n*n)+.5)/n)*2/.0254},{-float(sin(a)),0,-float(cos(a))}};
            Candidates data;data.words.fill(~0u);data.movers[1]=0x1234;
            std::array<unsigned char,2944> mask;mask.fill(1);
            unsigned removed=0;
            assert(apply(c,data,mask,removed));
            auto& bits=pool[references[s.offset+i]];
            for(unsigned w=0;w<92;w++)assert(data.words[w]==~(bits[w]&~data.movers[w]));
            ++tested;
        }
    }
    std::cout<<tested<<" directional lookups passed\n";
}
