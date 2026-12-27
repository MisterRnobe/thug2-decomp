#include "render_mobile/gles/world_probe.h"
#include <cassert>

#if defined(IPAD_WORLD_PROFILE)
using namespace render::world_probe;
#endif

int main()
{
#if defined(IPAD_WORLD_PROFILE)
    for (unsigned i = 1; i <= 8; ++i) {
        start();
        const bool sampled = i % 4 == 0;
        assert(active == sampled);
        auto begin = previous;
        {
            WORLD_DETAIL(pass);
            {
                WORLD_SCOPE(visibility);
                {
                    WORLD_SCOPE(tree);
                    if (sampled) assert(stage == tree);
                }
                if (sampled) assert(stage == visibility);
            }
#ifdef IPAD_WORLD_LIGHT
            assert(stage == other);
#else
            if (sampled) assert(stage == pass);
#endif
        }
        stop();
        assert(!active && stage == other);
        assert(current.calls[visibility] == unsigned(sampled));
        assert(current.calls[tree] == unsigned(sampled));
        uint64_t sum = 0;
        for (auto elapsed : current.ticks) sum += elapsed;
        assert(sum == previous - begin);
    }
#else
    WORLD_DETAIL(pass);
    WORLD_SCOPE(visibility);
#endif
}
