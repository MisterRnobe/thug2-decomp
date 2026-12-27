// Reuse the production selectors for previously specialized NewFlat sources.
#include "render_mobile/mobile_particles.h"
#include <iostream>

int main()
{
    using namespace render::mobile_particles;
    unsigned label,texture,local;
    float radius;
    while (std::cin>>label>>texture>>radius>>local) {
        const auto mist=local ? Mist::none : mistFor(label,texture,radius);
        if (!sprayDivisor(label) || mist==Mist::jet) std::cout<<"ribbon";
        else if (mist==Mist::vent || mist==Mist::splash ||
                 (!local && clusterFor(label,texture)!=Cluster::none)) std::cout<<"cluster";
        else if (mist==Mist::drops || sprayDivisor(label)>1) std::cout<<"drops";
        else std::cout<<"other";
        std::cout<<'\n';
    }
}
