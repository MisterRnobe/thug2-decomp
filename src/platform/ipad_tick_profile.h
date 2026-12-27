#pragma once

#ifdef IPAD_TICK_PROFILE
#include <array>
#include <mach/mach_time.h>
#include <cstdint>
#include <unordered_map>
#include <pthread.h>

namespace ipad_tick {
enum Phase { systemTasks, logic, objects, scripts, animation, models, movement, rays, input, events, pose, rig, skipped, drawn, pacing, count };
struct Sample {
    std::array<int64_t, count> ns{};
    std::array<unsigned, count> calls{};
};
inline int64_t elapsedNs(uint64_t start)
{
    const auto ticks = mach_absolute_time() - start;
    static const auto scale = [] {
        mach_timebase_info_data_t info{};
        mach_timebase_info(&info);
        return static_cast<double>(info.numer) / info.denom;
    }();
    return static_cast<int64_t>(ticks * scale);
}
#ifdef IPAD_TICK_HALVES
struct Schedule {
    unsigned lagUs{}, resets{}, window{};
};
inline Schedule schedule;
#endif
inline Sample current;
inline bool recording;

// Sample every seventh entity pass to limit the cost of timing tiny components.
// The outer objects scope is still open, so nested phases have already
// subtracted their elapsed time from current.ns[objects].
struct ComponentStats {
    int64_t totalNs{}, ownNs{};
    unsigned calls{}, suspended{};
};
inline std::unordered_map<uint32_t, ComponentStats> components;
inline unsigned entityTicks{}, sampledTicks{};
inline bool sampleComponents{};

template<class Work>
void measureComponent(uint32_t type, Work work)
{
    if (!sampleComponents) {
        work();
        return;
    }
    const auto before = current.ns[objects];
    const auto start = mach_absolute_time();
    work();
    const auto elapsed = elapsedNs(start);
    auto& stats = components[type];
    ++stats.calls;
    stats.totalNs += elapsed;
    stats.ownNs += elapsed + current.ns[objects] - before;
}

// Only the main thread contributes. Charge nested work to the innermost scope.
class Scope {
    static inline Scope* active;
    Scope* parent{};
    uint64_t start{};
    Phase phase;
    bool enabled;
public:
    explicit Scope(Phase p) : phase(p), enabled(pthread_main_np() && recording)
    {
        if (!enabled)
            return;
        parent = active;
        active = this;
        ++current.calls[phase];
        start = mach_absolute_time();
    }
    ~Scope()
    {
        if (!enabled)
            return;
        const auto elapsed = elapsedNs(start);
        current.ns[phase] += elapsed;
        if (parent)
            current.ns[parent->phase] -= elapsed;
        active = parent;
    }
};
} // namespace ipad_tick
#endif
