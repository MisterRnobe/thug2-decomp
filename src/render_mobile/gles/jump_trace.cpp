#ifdef IPAD_WATER_SNAPSHOT
#include "render_mobile/water_snapshot.h"
#endif
#include "render_mobile/gles/retina_probe.h"
#ifdef IPAD_SIZE_PROBE
#include "render_mobile/size_probe.h"
#endif
#include "render_mobile/hlod_probe.h"
#ifdef IPAD_GEOMETRY_PROBE
#include "render_mobile/geometry_probe.h"
#endif
#include "render_mobile/gles/order_probe.h"
#include "atlas_probe.h"
#include "residency_probe.h"
#include "bake_probe.h"
#include "platform/ipad_algorithm_audit.h"
#include "platform/ipad_tick_profile.h"
#include "jump_trace.h"
#include "world_probe.h"
#include "layer_probe.h"
#include "stream_probe.h"
#include "batch_probe.h"
#include "mip_probe.h"
#include "discard_probe.h"
#include "particle_probe.h"
#include "render_mobile/compact_skin.h"
#ifdef IPAD_CACHE_COMPARE
#include "state_cache.h"
#endif
#ifdef IPAD_WAIT_TRACE
#include <map>
#include <string_view>
#endif
#include "render_mobile/mobile_particles.h"
#include "render_mobile/world.h"
#include "engine/gfx/renderer.h"
#include "engine/gfx/render_camera.h"
#include "particles.h"
#include "targets.h"
#ifdef IPAD_GURNEY
#include "effects.h"
#include "render_mobile/mobile_range.h"
#endif
#include <SDL3/SDL.h>
#include <array>
#include <mach/mach.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "wait_trace.h"
#include "shader_probe.h"
#include "texture_probe.h"

namespace render::gles::trace {
namespace {
int64_t threadMicros()
{
    thread_basic_info_data_t info{};
    mach_msg_type_number_t size = THREAD_BASIC_INFO_COUNT;
    if (thread_info(pthread_mach_thread_np(pthread_self()), THREAD_BASIC_INFO,
                    reinterpret_cast<thread_info_t>(&info), &size) != KERN_SUCCESS)
        return -1;
    return (int64_t(info.user_time.seconds) + info.system_time.seconds) * 1000000 +
           info.user_time.microseconds + info.system_time.microseconds;
}

#ifdef IPAD_CITY_ROUTE
struct Stamp {
    uint64_t wall;
    int64_t cpu;
};
using Timeline = std::array<Stamp, 1 + unsigned(Boundary::end)>;
Timeline timeline{};
#ifdef IPAD_WAIT_TRACE
struct LongCall {
    uint64_t end;
    const char* name;
    uint64_t elapsed;
};
std::vector<LongCall> longCalls;
mach_timebase_info_data_t clockScale{};
struct Poll {
    uint64_t when;
    const char* label;
    int state;
};
struct Sampler {
    std::vector<Poll> polls;
    std::atomic<bool> stop{};
    SDL_Thread* worker{};
    thread_t mainPort{};
    unsigned failures{};

    void start()
    {
        stop.store(false, std::memory_order_relaxed);
        polls.reserve(90000);
        mainPort = pthread_mach_thread_np(pthread_self());
        worker = SDL_CreateThread([](void* context) -> int {
            auto& self = *static_cast<Sampler*>(context);
            while (!self.stop.load(std::memory_order_relaxed)) {
                SDL_Delay(2);
                thread_basic_info_data_t info{};
                mach_msg_type_number_t size = THREAD_BASIC_INFO_COUNT;
                const auto before = SDL_GetTicksNS();
                auto label = currentCall.load(std::memory_order_relaxed);
                if (thread_info(self.mainPort, THREAD_BASIC_INFO,
                                reinterpret_cast<thread_info_t>(&info), &size) != KERN_SUCCESS) {
                    ++self.failures;
                    continue;
                }
                if (label != currentCall.load(std::memory_order_relaxed)) label = "transition";
                const auto after = SDL_GetTicksNS();
                if (after - before > 500000) label = "uncertain";
                self.polls.push_back({before + (after - before)/2, label ? label : "other", info.run_state});
            }
            return 0;
        }, "THUG2 waits", this);
        if (!worker) SDL_Log("wait sampler failed: %s", SDL_GetError());
    }
    void finish()
    {
        if (!worker) return;
        stop.store(true, std::memory_order_relaxed);
        SDL_WaitThread(worker, nullptr);
        worker = nullptr;
        SDL_Log("wait samples %u failures %u", unsigned(polls.size()), failures);
    }
    ~Sampler() { finish(); }
};
Sampler sampler;
#endif
#endif
bool captureNext{};
struct Sample {
    unsigned tick, steps;
    float rider, camera;
    uint64_t pre, draw, swap, opaque, late;
    unsigned calls, sprites, large, half, layers;
    mobile::Stats stats;
    ipad_tick::Sample cpu;
#ifdef IPAD_TICK_HALVES
    ipad_tick::Schedule schedule;
#endif
    int64_t threadUs;
    float x, z;
#ifdef IPAD_CITY_ROUTE
    Timeline stamps;
#ifdef IPAD_GURNEY
    unsigned scale, range;
    bool direct, presented;
    float cameraX, cameraZ;
    mobile_particles::Mode particlesMode;
#endif
#ifdef IPAD_RESIDENCY_AUDIT
    mobile::residency::Frame residency;
    unsigned bridges;
#ifdef IPAD_HLOD_PROBE
    mobile::hlod::Frame clusters;
#endif
#ifdef IPAD_GEOMETRY_PROBE
    mobile::geometry_probe::Frame geometry;
#endif
#ifdef IPAD_ORDER_PROBE
    mobile::order_probe::Frame order;
#endif
#ifdef IPAD_BAKE_POTENTIAL_PROBE
    mobile::bake::Frame bake;
#ifdef IPAD_ATLAS_PROBE
    mobile::atlas::Frame atlas;
#endif
#endif
#ifdef IPAD_PREPARED_MATERIAL
    unsigned lookups, hits;
#endif
#endif
#ifdef IPAD_WORLD_PROFILE
#ifdef IPAD_RETINA_PROFILE
    retina::Frame ui;
#ifdef IPAD_SIZE_PROBE
    mobile::size_probe::Frame sizes;
#endif
#endif
    world_probe::Frame world;
#ifdef IPAD_ALGORITHM_AUDIT
    ipad_audit::Counts audit;
#endif
#endif
#endif
};
} // namespace
#ifdef IPAD_CITY_ROUTE
#ifdef IPAD_WAIT_TRACE
void CallLabel::record(const char* name, uint64_t elapsed)
{
    longCalls.push_back({SDL_GetTicksNS(), name, elapsed * clockScale.numer / clockScale.denom});
}
#endif
// No GPU barriers. Keep both clocks at each boundary, including the actual
// swap call, separately from renderbuffer setup and diagnostic logging.
void mark(Boundary boundary)
{
    if (!ipad_tick::recording) return;
#ifdef IPAD_WORLD_PROFILE
    if (boundary == Boundary::world) world_probe::start();
    if (boundary == Boundary::particles || boundary == Boundary::end) world_probe::stop();
#endif
    if (boundary == Boundary::world) timeline = {};
#ifdef IPAD_RESIDENCY_AUDIT
    if (boundary == Boundary::world) {
        mobile::residency::current = {};
#ifdef IPAD_HLOD_PROBE
        mobile::hlod::current = {};
#endif
#ifdef IPAD_GEOMETRY_PROBE
        mobile::geometry_probe::current = {};
#endif
#ifdef IPAD_ORDER_PROBE
        mobile::order_probe::current = {};
        mobile::order_probe::probe.begin();
#endif
        mobile::residency::bridges = 0;
#ifdef IPAD_BAKE_POTENTIAL_PROBE
        mobile::bake::current = {};
#ifdef IPAD_ATLAS_PROBE
        mobile::atlas::current = {};
        mobile::atlas::probe.previous = nullptr;
#endif
#endif
#ifdef IPAD_PREPARED_MATERIAL
        mobile::residency::lookups = mobile::residency::hits = 0;
#endif
        mobile::residency::active = true;
    }
    if (boundary == Boundary::particles || boundary == Boundary::end)
        mobile::residency::active = false;
#endif
    timeline[unsigned(boundary)] = {SDL_GetTicksNS(), threadMicros()};
}
#endif
void request_capture() { captureNext = true; }

// Only the game's drawable. The synchronous read and file write happen inside
// the warm-up interval and never enter the timed comparison.
void capture()
{
    if (!captureNext || cancelled)
        return;
    captureNext = false;
    const auto* tmp = std::getenv("TMPDIR");
#ifdef IPAD_BO_WORLD
    if (!tmp || !*tmp) tmp = "/var/tmp";
#endif
    if (!tmp)
        return;
    GLint w = 0, h = 0;
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &w);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &h);
    if (w < 2 || h < 2 || w > 4096 || h > 4096)
        return;
    std::vector<uint8_t> pixels(size_t(w) * h * 4);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
#ifdef IPAD_EFFECT_COMPARE
    auto path = std::string(tmp) + "/thug2-effect-" + std::to_string(mobile_particles::captureIndex) + ".ppm";
#elif defined(IPAD_WATER_SHOTS) && defined(IPAD_FLIP_COMPARE)
    auto path = std::string(tmp) + "/thug2-water-" + std::to_string(mobile_particles::sprayVariant) + ".ppm";
#elif defined(IPAD_WATER_SHOTS)
    auto path = std::string(tmp) + "/thug2-water-" + std::to_string(mobile_particles::waterDivisor) + ".ppm";
#elif defined(IPAD_SKIN_COMPARE)
    auto path = std::string(tmp) + (mobile::compact_skin::enabled ? "/thug2-compact.ppm" : "/thug2-original.ppm");
#elif defined(IPAD_PARTICLE_COMPARE)
    auto path = std::string(tmp) + (particle_probe::enabled ? "/thug2-split.ppm" : "/thug2-unified.ppm");
#elif defined(IPAD_DISCARD_COMPARE)
    auto path = std::string(tmp) + (mobile::discard_probe::enabled ? "/thug2-skip.ppm" : "/thug2-cutoff.ppm");
#elif defined(IPAD_MIP_COMPARE)
    auto path = std::string(tmp) + (mip_probe::enabled ? "/thug2-mip.ppm" : "/thug2-linear.ppm");
#elif defined(IPAD_LAYER_COMPARE)
    auto path = std::string(tmp) + (mobile::layer_probe::enabled ? "/thug2-layers.ppm" : "/thug2-original.ppm");
#elif defined(IPAD_RESIDENT_COMPARE)
    auto path = std::string(tmp) + (mobile::batch_probe::resident ? "/thug2-batch.ppm" : "/thug2-single.ppm");
#elif defined(IPAD_BATCH_COMPARE)
    auto path = std::string(tmp) + (mobile::batch_probe::enabled ? "/thug2-batch.ppm" : "/thug2-single.ppm");
#elif defined(IPAD_STREAM_COMPARE)
    auto path = std::string(tmp) + (mobile::stream_probe::enabled ? "/thug2-stream.ppm" : "/thug2-client.ppm");
#elif defined(IPAD_CACHE_COMPARE)
    auto path = std::string(tmp) + (glstate::enabled ? "/thug2-cache.ppm" : "/thug2-base.ppm");
#else
    auto path = std::string(tmp) + "/thug2-" + mobile_particles::name() + ".ppm";
#endif
    if (auto* f = std::fopen(path.c_str(), "wb")) {
#if defined(IPAD_GURNEY_LAYERS) || defined(IPAD_FLIP_COMPARE)
        int step = 1;
#else
        int step = w >= 1500 ? 3 : 2;
#endif
        std::fprintf(f, "P6\n%d %d\n255\n", w / step, h / step);
        std::vector<uint8_t> row((w / step) * 3);
        for (int y = 0; y < h / step; ++y) {
            auto* p = pixels.data() + (h - 1 - y * step) * w * 4;
            for (int x = 0; x < w / step; ++x)
                for (int c = 0; c < 3; c++)
                    row[3 * x + c] = p[step * 4 * x + c];
            std::fwrite(row.data(), 1, row.size(), f);
        }
        std::fclose(f);
    }
}
#ifdef IPAD_GPU_PROFILE
namespace {
std::array<uint64_t, 3> waits{}, ends{};
}
void checkpoint(unsigned stage)
{
    if (probe != Probe::serial || cancelled)
        return;
    if (stage < 2)
        finish_target();
    const auto start = SDL_GetTicksNS();
    glFinish();
    ends[stage] = SDL_GetTicksNS();
    waits[stage] = ends[stage] - start;
}

// The serial pass measures blocking at explicit barriers. Normal passes
// retain CPU/GPU overlap and supply the comparable end-to-end times.
static void compare_gpu(uint64_t pre, uint64_t draw, uint64_t swap)
{
    using namespace mobile_particles;
    constexpr Probe order[] = {Probe::normal, Probe::maskParticles, Probe::noBloom, Probe::smallScene, Probe::noParticles, Probe::serial,
                               Probe::serial, Probe::noParticles, Probe::smallScene, Probe::noBloom, Probe::maskParticles, Probe::normal};
    constexpr const char* names[] = {"normal", "noBloom", "smallScene", "noParticles", "serial", "maskParticles"};
    static unsigned pass{}, count{};
    static uint64_t duration{}, post{}, hud{}, switches{}, effects{};
    static std::array<uint64_t, 3> blocked{};
    if (cancelled || tick < 1050 || pass >= std::size(order)) {
        if (probe == Probe::maskParticles)
            particles::shutdown();
        probe = Probe::normal;
        return;
    }
    probe = order[pass];
    requested = probe == Probe::noParticles ? Mode::off : diagnosticMode;
    if (count == 1 && pass == 0)
        captureNext = true;
    if (++count <= 8)
        return;
    duration += pre + draw + swap;
    switches += mobile::stats.switches;
    effects += mobile::stats.effects;
    if (probe == Probe::serial) {
        for (unsigned i = 0; i < 3; ++i)
            blocked[i] += waits[i];
        post += ends[1] - ends[0];
        hud += ends[2] - ends[1];
    }
    constexpr unsigned frames = 36;
    if (count == frames + 8) {
        constexpr double ms = 1.e-6 / frames;
        SDL_Log("route gpu %u %s ms=%.2f fps=%.2f scale=%u switches=%.1f effects=%.1f sceneWait=%.2f postWait=%.2f hudWait=%.2f post=%.2f hud=%.2f GL=%x",
                pass, names[static_cast<unsigned>(probe)], duration * ms, frames * 1.e9 / duration, sceneScale,
                double(switches)/frames, double(effects)/frames, blocked[0]*ms, blocked[1]*ms, blocked[2]*ms, post*ms, hud*ms, glGetError());
        count = 0;
        duration = post = hud = switches = effects = 0;
        blocked = {};
        ++pass;
        const auto next = pass == std::size(order) ? Probe::normal : order[pass];
        if ((probe == Probe::maskParticles) != (next == Probe::maskParticles))
            particles::shutdown();
        probe = next;
        requested = probe == Probe::noParticles ? Mode::off : diagnosticMode;
    }
}
#else
// Sample each particle configuration twice in reverse order to reduce thermal drift.
// Discard the first ten frames after changing attachments or camera.
static void compare_effects(uint64_t pre, uint64_t draw, uint64_t swap)
{
    using namespace mobile_particles;
    constexpr Mode order[] = {Mode::full,    Mode::half, Mode::quarter, Mode::off,  Mode::limited,
                              Mode::limited, Mode::off,  Mode::quarter, Mode::half, Mode::full};
    static unsigned pass{}, count{};
    static uint64_t before{}, render{}, present{}, quads{}, reduced{};
    if (cancelled || tick < 1050 || pass >= std::size(order))
        return;
    if (mode != order[pass]) {
        requested = order[pass];
        return;
    }
    if (count == 1 && pass < 5)
        captureNext = true;
    if (++count <= 10)
        return;
    before += pre;
    render += draw;
    present += swap;
    quads += sprites;
    reduced += particles::rendered;
    if (count == 70) {
        SDL_Log("route effects %u %s fps=%.2f pre=%.2f draw=%.2f swap=%.2f sprites=%.1f reduced=%.1f", pass, name(),
                60.e9 / (before + render + present), before / 60.e6, render / 60.e6, present / 60.e6, quads / 60.,
                reduced / 60.);
        count = 0;
        before = render = present = quads = reduced = 0;
        ++pass;
        requested = pass == std::size(order) ? diagnosticMode : order[pass];
    }
}
#endif
void frame(uint64_t pre, uint64_t draw, uint64_t swap, unsigned calls)
{
#ifdef IPAD_WATER_SNAPSHOT
    water_snapshot::frame(pre + draw + swap, swap);
#endif
    static unsigned count{}, last{};
    static bool done{};
#ifdef IPAD_GPU_PROFILE
    compare_gpu(pre, draw, swap);
#else
    if (!cityEnd) compare_effects(pre, draw, swap);
#endif
#ifdef IPAD_ALGORITHM_AUDIT
    const auto audit = ipad_audit::current;
    ipad_audit::current = {};
#endif
#ifdef IPAD_TICK_HALVES
    const auto schedule = ipad_tick::schedule;
    ipad_tick::schedule = {};
#endif
    const auto cpu = ipad_tick::current;
    ipad_tick::current = {};
    const unsigned end = cityEnd ? cityEnd : 975;
#ifdef IPAD_WAIT_TRACE
    bool enabled = tick && tick < end && !cancelled && !done;
    if (enabled && !CallLabel::threshold) {
        longCalls.reserve(8192);
        mach_timebase_info(&clockScale);
        CallLabel::threshold = 1000000ULL * clockScale.denom / clockScale.numer;
    }
    if (!enabled) CallLabel::threshold = 0;
#ifdef IPAD_WAIT_COMPARE
    enabled = enabled && sampleWaits;
#endif
    if (!enabled)
        sampler.finish();
    else if (!sampler.worker)
        sampler.start();
#endif
#ifdef IPAD_SHADER_TRACE
    shader_probe::present(tick);
    if (cancelled) shader_probe::done = true;
#endif
#ifdef IPAD_TEXTURE_TRACE
    if (cancelled) texture_probe::done = true;
#endif
    if (cityEnd && cancelled) done = true;
    ipad_tick::recording = tick && tick < end && !done;
    if (done || !tick)
        return;
    static std::vector<Sample> samples(cityEnd ? cityEnd + 1 : 1024);
    static int64_t previousUs = -1;
#ifdef IPAD_CITY_ROUTE
    const auto nowUs = timeline.back().wall ? timeline.back().cpu : -1;
#else
    const auto nowUs = threadMicros();
#endif
    const auto threadUs = previousUs >= 0 && nowUs >= previousUs ? nowUs - previousUs : -1;
    previousUs = nowUs;
    if (tick >= 75 && count < samples.size()) {
        samples[count++] = {tick,
                            tick - last,
                            riderY,
                            renderer().render_camera().position[1],
                            pre,
                            draw,
                            swap,
                            mobile::stats.opaqueNs,
                            mobile::stats.lateNs,
                            calls,
                            mobile_particles::sprites,
                            mobile_particles::oversized,
                            particles::rendered,
                            particles::layers,
                            mobile::stats, cpu,
#ifdef IPAD_TICK_HALVES
                            schedule,
#endif
                            threadUs, riderX, riderZ
#ifdef IPAD_CITY_ROUTE
                            , timeline
#ifdef IPAD_GURNEY
                            , sceneScale, mobile_range::metres, directApplied, presented,
                              renderer().render_camera().position[0], renderer().render_camera().position[2],
                              mobile_particles::mode
#endif
#ifdef IPAD_RESIDENCY_AUDIT
                            , mobile::residency::current, mobile::residency::bridges
#ifdef IPAD_HLOD_PROBE
                            , mobile::hlod::current
#endif
#ifdef IPAD_GEOMETRY_PROBE
                            , mobile::geometry_probe::current
#endif
#ifdef IPAD_ORDER_PROBE
                            , mobile::order_probe::current
#endif
#ifdef IPAD_BAKE_POTENTIAL_PROBE
                            , mobile::bake::current
#ifdef IPAD_ATLAS_PROBE
                            , mobile::atlas::current
#endif
#endif
#ifdef IPAD_PREPARED_MATERIAL
                            , mobile::residency::lookups, mobile::residency::hits
#endif
#endif
#ifdef IPAD_WORLD_PROFILE
#ifdef IPAD_RETINA_PROFILE
                            , retina::current
#ifdef IPAD_SIZE_PROBE
                            , mobile::size_probe::current
#endif
#endif
                            , world_probe::current
#ifdef IPAD_ALGORITHM_AUDIT
                            , audit
#endif
#endif
#endif
        };
    }
    last = tick;
    if (tick < end && count < samples.size())
        return;
    // Keep device logging out of the measured interval.
    done = true;
#ifdef IPAD_SHADER_TRACE
    shader_probe::report();
#elif defined(IPAD_TEXTURE_TRACE)
    texture_probe::report();
#endif
    for (const auto& [type, stats] : ipad_tick::components)
        SDL_Log("component %08x %u %u %u %.3f %.3f", type, ipad_tick::sampledTicks, stats.calls,
                stats.suspended, stats.totalNs * 1e-6, stats.ownNs * 1e-6);
    SDL_Log("jump tick steps riderY cameraY pre_ms draw_ms swap_ms opaque_ms late_ms calls sprites large half layers "
            "mesh skin vertices rigid multi anim bias other direct directSkin layered solid shadows glyphs hudSprites particleQuads fallbackQuads effects trails switches allocations blocked queued passes ticks skips qbCalls rayCalls system_ms logic_ms objects_ms qb_ms anim_ms models_ms movement_ms rays_ms skipped_ms drawn_ms events_ms pose_ms rig_ms pumps poses rigs thread_ms input_ms x z uploads uploadVertices compiled deferred pace_ms");
#ifdef IPAD_WAIT_TRACE
    auto poll = sampler.polls.begin();
    auto call = longCalls.begin();
#endif
#ifdef IPAD_WORLD_PROFILE
    mach_timebase_info_data_t scale{};
    mach_timebase_info(&scale);
    std::string labels;
    for (auto name : world_probe::names) labels += std::string(" ") + name;
    SDL_Log("worldprofile tick%s", labels.c_str());
#endif
#ifdef IPAD_ALGORITHM_AUDIT
    std::string auditLabels;
    for (auto name : ipad_audit::names) auditLabels += std::string(" ") + name;
    SDL_Log("algorithm tick%s", auditLabels.c_str());
#endif
    for (unsigned i = 0; i < count; ++i) {
        auto& s = samples[i];
#ifdef IPAD_GURNEY
        SDL_Log("gurney sample %u %u %u %u %u %.1f %.1f %s", s.tick, s.scale, s.range, unsigned(s.direct),
                unsigned(s.presented), s.cameraX, s.cameraZ,
                s.particlesMode == mobile_particles::Mode::limited ? "limited" :
                s.particlesMode == mobile_particles::Mode::half ? "half" :
                s.particlesMode == mobile_particles::Mode::quarter ? "quarter" :
                s.particlesMode == mobile_particles::Mode::off ? "off" : "other");
#endif
#ifdef IPAD_RESIDENCY_AUDIT
        std::string residencyLine;
        for (const auto& c : s.residency) {
            char values[64];
            std::snprintf(values, sizeof(values), " %u %u %u %u", c.draws, c.indices,
                          c.vertexBytes, c.indexBytes);
            residencyLine += values;
        }
        SDL_Log("residency %u%s", s.tick, residencyLine.c_str());
#ifdef IPAD_HLOD_PROBE
        std::string clusters;
        for (auto& c : s.clusters.counts) {
            char values[88];
            std::snprintf(values,sizeof(values)," %u %u %u %u %u %u",
                          c.groups,c.meshes,c.faces,c.removed,c.partialGroups,c.partialRemoved);
            clusters += values;
        }
        SDL_Log("hlod %u %u%s",s.tick,s.clusters.draws,clusters.c_str());
#endif
#ifdef IPAD_GEOMETRY_PROBE
        const auto& g = s.geometry;
        std::string ranges;
        for (auto& r : g.ranges) {
            char values[112];
            std::snprintf(values,sizeof(values)," %u %u %u %u %u %u %u %u",
                          r.meshes,r.faces,r.vertices,r.interior,r.removable,r.dense,r.tiny,r.tinyFaces);
            ranges += values;
        }
        SDL_Log("geomlod %u %u %u %u %u %u%s",s.tick,g.visible,g.missing,g.faces,g.vertices,g.fixedFaces,ranges.c_str());
#endif
#ifdef IPAD_ORDER_PROBE
        auto& o = s.order;
        SDL_Log("opaque_order %u %u %u %u %u %u",s.tick,o.draws,o.eligible,o.strict,o.loose,o.ceiling);
        SDL_Log("regional %u %u %u %u %u",s.tick,o.measured,o.adjacent,o.regional,o.splits);
#endif
#ifdef IPAD_BAKE_POTENTIAL_PROBE
        std::string counts;
        for (auto value : s.bake.meshes) counts += " " + std::to_string(value);
        SDL_Log("bake %u%s %u", s.tick, counts.c_str(), s.bake.migrated);
#ifdef IPAD_ATLAS_PROBE
        auto& a = s.atlas;
        SDL_Log("atlas %u %u %u %u %u %u %u %u",s.tick,a.draws,a.baked,a.adjacent,a.compatible,a.small,a.large,a.continuous);
#endif
#endif
#ifdef IPAD_PREPARED_MATERIAL
        SDL_Log("prepared_material %u %u %u", s.tick, s.lookups, s.hits);
#endif
#ifdef IPAD_LAYER_GAPS
        SDL_Log("layer_gaps %u %u", s.tick, s.bridges);
#endif
#endif
#ifdef IPAD_ALGORITHM_AUDIT
        std::string data;
        for (auto n : s.audit) data += " " + std::to_string(n);
        SDL_Log("algorithm %u%s", s.tick, data.c_str());
#endif
#ifdef IPAD_WORLD_PROFILE
#ifdef IPAD_RETINA_PROFILE
#ifdef IPAD_SIZE_PROBE
        std::string counts;
        auto appendCounts = [&](const auto& c) {
            counts += " " + std::to_string(c.meshes) + " " + std::to_string(c.triangles) + " " + std::to_string(c.calls);
        };
        appendCounts(s.sizes.total);
        for (auto& c : s.sizes.below) appendCounts(c);
        SDL_Log("sizeprobe %u%s",s.tick,counts.c_str());
#endif
        const auto& ui = s.ui;
#ifdef IPAD_SWAP_PROBE
#if IPAD_SWAP_PROBE == 2
        SDL_Log("swapview %u %u",s.tick,ui.viewports);
#endif
        SDL_Log("swapcheck %u %u %u %.6f %.6f %u %u", s.tick, unsigned(IPAD_SWAP_PROBE),
                ui.sync, ui.finishNs*1e-6, ui.presentNs*1e-6, ui.ok, ui.error);
#endif
        SDL_Log("retina %u %.6f %u %.6f %u %.6f %u %.6f %u", s.tick, ui.ns[0]*1e-6,ui.calls[0],
                ui.ns[1]*1e-6,ui.calls[1],ui.ns[2]*1e-6,ui.calls[2],ui.ns[3]*1e-6,ui.calls[3]);
#endif
        if (s.world.calls[world_probe::other]) {
            std::string line;
            for (unsigned j = 0; j < world_probe::count; ++j) {
                char pair[64];
                std::snprintf(pair, sizeof(pair), " %.5f %u", s.world.ticks[j]*1e-6*scale.numer/scale.denom,
                              s.world.calls[j]);
                line += pair;
            }
            SDL_Log("worldprofile %u%s", s.tick, line.c_str());
        }
#endif
#ifdef IPAD_CITY_ROUTE
        if (i) {
            std::string values;
            auto prev = samples[i - 1].stamps.back();
            for (const auto& stamp : s.stamps) {
                if (!prev.wall || stamp.wall < prev.wall || prev.cpu < 0 || stamp.cpu < prev.cpu) {
                    values.clear();
                    break;
                }
                char pair[64];
                std::snprintf(pair, sizeof(pair), " %.3f %.3f", (stamp.wall - prev.wall)*1e-6,
                              (stamp.cpu - prev.cpu)*1e-3);
                values += pair;
                prev = stamp;
            }
            if (!values.empty()) SDL_Log("phase %u%s", s.tick, values.c_str());
#ifdef IPAD_WAIT_TRACE
            // Match on monotonic time only after the worker has stopped.
            if (!values.empty()) {
                while (call != longCalls.end() && call->end < samples[i-1].stamps.back().wall) ++call;
                while (poll != sampler.polls.end() && poll->when < samples[i-1].stamps.back().wall) ++poll;
                for (unsigned stage = 0; stage < s.stamps.size(); ++stage) {
                    while (call != longCalls.end() && call->end < s.stamps[stage].wall) {
                        SDL_Log("longgl %u %u %s %.3f", s.tick, stage, call->name, call->elapsed*1e-6);
                        ++call;
                    }
                    std::map<std::string_view, std::array<unsigned, 3>> counts;
                    while (poll != sampler.polls.end() && poll->when < s.stamps[stage].wall) {
                        auto& group = counts[poll->label];
                        ++group[poll->state == TH_STATE_WAITING ? 0 : poll->state == TH_STATE_RUNNING ? 1 : 2];
                        ++poll;
                    }
                    for (auto& [label, n] : counts)
                        SDL_Log("poll %u %u %s %u %u %u", s.tick, stage, label.data(), n[0], n[1], n[2]);
                }
            }
#endif
        }
#endif
        const auto& m = s.stats;
#ifdef IPAD_TICK_HALVES
        SDL_Log("schedule %u %u %u %u %u", s.tick, IPAD_TICK_HALVES, s.schedule.lagUs,
                s.schedule.resets, s.schedule.window);
#endif
        const auto& callsByPhase = s.cpu.calls;
        const auto& ns = s.cpu.ns;
        SDL_Log("jump %u %u %.1f %.1f %.2f %.2f %.2f %.2f %.2f %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u "
                "%u %u %u %u %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f "
                "%.3f %.3f %.3f %u %u %u %.3f %.3f %.1f %.1f %u %u %u %u %.3f",
                s.tick, s.steps, s.rider, s.camera, s.pre * 1e-6, s.draw * 1e-6, s.swap * 1e-6, s.opaque * 1e-6,
                s.late * 1e-6, s.calls, s.sprites, s.large, s.half, s.layers, m.objects, m.skins, m.skinVertices,
                m.rigid, m.multi, m.animated, m.bias, m.other, m.direct, m.directSkin, m.layered, m.solid, m.shadows, m.glyphs, m.sprites,
                m.particleQuads, m.fallbackQuads, m.effects, m.trails, m.switches, m.allocations, m.blocked, m.queued, m.passes,
                callsByPhase[ipad_tick::logic], callsByPhase[ipad_tick::skipped], callsByPhase[ipad_tick::scripts],
                callsByPhase[ipad_tick::rays], ns[ipad_tick::systemTasks] * 1e-6, ns[ipad_tick::logic] * 1e-6,
                ns[ipad_tick::objects] * 1e-6, ns[ipad_tick::scripts] * 1e-6, ns[ipad_tick::animation] * 1e-6,
                ns[ipad_tick::models] * 1e-6, ns[ipad_tick::movement] * 1e-6, ns[ipad_tick::rays] * 1e-6,
                ns[ipad_tick::skipped] * 1e-6, ns[ipad_tick::drawn] * 1e-6,
                ns[ipad_tick::events] * 1e-6, ns[ipad_tick::pose] * 1e-6, ns[ipad_tick::rig] * 1e-6,
                callsByPhase[ipad_tick::events], callsByPhase[ipad_tick::pose], callsByPhase[ipad_tick::rig],
                s.threadUs * 1e-3, ns[ipad_tick::input] * 1e-6, s.x, s.z, m.uploads, m.uploadVertices, m.compiled, m.deferred, ns[ipad_tick::pacing] * 1e-6);
    }
}
} // namespace render::gles::trace
