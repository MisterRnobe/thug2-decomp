#pragma once
#ifdef IPAD_RETINA_PROFILE
#include <chrono>
#include <cstdint>
namespace render::retina {
enum Stage { text, sprite, shadow, effect, count };
struct Frame {
    uint64_t ns[count]{};
    unsigned calls[count]{};
#ifdef IPAD_SWAP_PROBE
    uint64_t finishNs{}, presentNs{};
    unsigned sync{}, ok{}, error{};
#if IPAD_SWAP_PROBE == 2
    unsigned viewports{};
#endif
#endif
};
inline Frame current, total;
// Render thread only. These are elapsed submission times, not GPU timings.
struct Timer {
    Stage stage;
    using Clock = std::chrono::steady_clock;
    Clock::time_point start = Clock::now();
    explicit Timer(Stage s) : stage(s) {}
    ~Timer() {
        current.ns[stage] += std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();
        ++current.calls[stage];
    }
};
}
#define RETINA_TIME(stage) ::render::retina::Timer retinaTimer(stage)
#else
#define RETINA_TIME(stage) ((void)0)
#endif
