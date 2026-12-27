#pragma once
#ifdef IPAD_ISOLATE
#include <SDL3/SDL_log.h>
#endif
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>
#include <cmath>

namespace render { struct GpuVertexBuffer; }
namespace render::mobile_particles {
enum class Mode { limited, full, half, quarter, off };
inline constexpr Mode diagnosticMode = Mode::quarter;
inline Mode mode = Mode::limited;
inline Mode requested = mode;
#ifdef IPAD_GURNEY_COST
enum class CostPass : unsigned { noDepth, noResolve, noQuads, control };
inline CostPass costPass = CostPass::control;
#endif
// Preserve the same near-camera cap when comparing different layer sizes.
inline bool limitReduced{};
inline unsigned sprites{}, oversized{};
#ifdef IPAD_ISOLATE
inline struct TourStats {
    bool active{};
    unsigned count{},calls{},sprites{},large{},peak{},slow{};
    uint64_t ns{},swap{},worst{};
    unsigned frameUs[128]{};
} tourStats;
inline int cannonMode=-1;
inline unsigned cannonTick{}, cannonFilter{}, cannonSecond{};
struct CannonProbe {
    unsigned id, tex, before=sprites, large=oversized;
    bool skip() const {
        return (cannonMode==2 && (id==cannonFilter || (cannonSecond && id==cannonSecond))) || (cannonMode==3 && tex==cannonFilter)
            || (cannonMode==4 && !tex) || (cannonMode==5 && tex);
    }
    ~CannonProbe(){
        if(cannonTick>=180 && cannonTick<960 && cannonTick%15==0 && sprites>before)
            SDL_Log("emitter %u %08x %08x %u %u",cannonTick,id,tex,sprites-before,oversized-large);
    }
};
#endif
// Zero selects the ribbon renderer. Positive values are diagnostic sprite divisors.
inline unsigned waterDivisor = 0;
inline unsigned sprayVariant = 12; // 0 classic, 6 flipbook, 12 broader flipbook
bool prepareSpray();
#ifdef IPAD_WATER_LAYERS
enum class WaterPass { normal, ribbons, mobile };
inline WaterPass waterPass = WaterPass::normal;
#endif
inline constexpr uint32_t damFoam = 0xc705151fu;
// DJ_Scripts.qb creates named fast emitters. Do not thin unrelated effects sharing the texture.
inline unsigned sprayDivisor(uint32_t name)
{
    if (mode != Mode::limited || waterDivisor == 1) return 1;
    switch (name) {
    case 0xe8e5692bu: // JOW_DJ_DamSpurt01
    case 0x71ec3891u: // JOW_DJ_DamSpurt02
    case 0x06eb0807u: // JOW_DJ_DamSpurt03
    case 0x988f9da4u: // JOW_DJ_DamSpurt04
    case 0xef88ad32u: // JOW_DJ_DamSpurt05
    case 0x7681fc88u: // JOW_DJ_DamSpurt06
    case 0x0186cc1eu: // JOW_DJ_DamSpurt07
        return waterDivisor;
    case 0x96e14de7u: // JOW_DJ_DamSpurt01a
    case 0xc0bbea61u: // JOW_DJ_DamSpurt07a
        return waterDivisor / 2;
    case damFoam: // JOW_DJ_DamFoam01
        if (!waterDivisor) return 12;
        return waterDivisor / 2;
    default: return 1;
    }
}
// The fourth random draw identifies the same drop after the burst head advances.
inline bool keepDrop(uint32_t seed, unsigned divisor)
{
    return divisor <= 1 || (seed * 0x9e3779b9u) <= UINT32_MAX / divisor;
}
enum class Atlas { original, water, effects, groups };
enum class GroupShape { sprites, sheet, trail };
bool draw_grouped(GpuVertexBuffer* buffer, unsigned first, unsigned quads, unsigned stride,
                  GroupShape shape, unsigned segments, uint32_t texture, bool remapEffect = false);
bool draw_group_stream(const uint8_t* vertices,unsigned stride,unsigned quads);
#ifdef IPAD_EFFECT_COMPARE
inline bool mergeEffects = true;
inline unsigned captureIndex{};
inline std::array<unsigned,3> effectQuads{};
#endif
inline constexpr unsigned effectRows = 27;
inline bool barrelFire(uint32_t label, uint32_t texture)
{
    // FireA01 and FireB01 in Boston. Other levels share dt_flametest01.
    return texture == 0x40dee0f2u && (label == 0xed69248cu || label == 0xef2f9ad5u);
}
inline constexpr uint32_t smokeNodes[]{
    0xf7df9b05u /* Bldg_smoke_01 */,
    0x69bb0ea6u /* Bldg_smoke_06 */,
    0xf9041337u /* Bldg_smoke_09 */,
    0x99c39ad2u /* Bldg_smoke_10 */,
    0x00cacb68u /* Bldg_smoke_13 */,
    0x971812e0u /* Bldg_smoke_18 */
};
inline constexpr uint32_t steamNodes[]{
    0xbc22b6ebu /* g_particle_steam_A_01 */,
    0x252be751u /* g_particle_steam_A_02 */
};
inline constexpr uint32_t pitNodes[]{
    0xae685c16u /* TRG_Particle_PitFireBottomA_Start */,
    0x9f80468bu /* TRG_Particle_PitFireBottomB_Start */,
    0x9d7b0415u /* TRG_Particle_PitFireTopA_Start */,
    0xac931e88u /* TRG_Particle_PitFireTopB_Start */
};
inline constexpr uint32_t torchNodes[]{
    0x6735775eu /* TRG_Particle_PoleTorchA_Start */,
    0x56dd6dc3u /* TRG_Particle_PoleTorchB_Start */,
    0xf0aa6677u /* TRG_Particle_PoleTorchC_Start */,
    0x350d58f9u /* TRG_Particle_PoleTorchD_Start */,
    0x09098699u /* TRG_Particle_PitTorchFireA_Start */,
    0x38e19c04u /* TRG_Particle_PitTorchFireB_Start */,
    0x9e9697b0u /* TRG_Particle_PitTorchFireC_Start */,
    0x5b31a93eu /* TRG_Particle_PitTorchFireD_Start */
};
inline constexpr uint32_t altarNodes[]{
    0xc0d5587du /* TRG_Particle_AltarFireA_Start */,
    0xf13d42e0u /* TRG_Particle_AltarFireB_Start */
};

// Shared node names also occur on other maps. Match the material as well.
enum class Mist { none, vent, jet, drops, splash };
inline Mist mistFor(uint32_t label,uint32_t texture,float startRadius)
{
    if (texture==0x934d4e5eu) { // apm_spray_01
        switch (label) {
        case 0x9ebfd52bu: case 0xf0a3d4fcu: case 0xdc2d4c2fu: case 0x45241d95u:
            return startRadius==35.f ? Mist::vent : Mist::none; // BO ParticleBox_01, _10, _4, _7
        case 0xe99ffaf8u: case 0x07919bd4u: case 0x99f50e77u:
            return Mist::jet; // DJ ValveSpurt01, 03, 04
        case 0x22058722u: case 0x6d4411e5u:
            return Mist::splash; // ValveSpurt03b, 04b
        }
    }
    if (texture==0xb32a6258u &&
        (label==0x893ab41au || label==0xbb0cd698u || label==0xf44d405fu))
        return Mist::drops; // ValveSpurt01a, 03a, 04a
    return Mist::none;
}
#ifdef IPAD_MIST_COMPARE
inline bool simplifyMist = true;
inline bool comparePlumes{}, enablePlumes=true;
enum class VentTest { normal, off, single, half, quarter, cap, contour, shader, allShaders };
inline VentTest ventTest{};
inline bool ventDraw{};
inline bool measureAggregate{}, skipSpread{true};
inline unsigned expired{}, skipped{};
#endif
enum class Cluster { none, barrel, smoke, steam, pit, torch, vent, splash };
inline Cluster clusterFor(uint32_t label, uint32_t texture)
{
    auto listed = [label](const auto& nodes) {
        for (auto id : nodes) if (id == label) return true;
        return false;
    };
    if (barrelFire(label, texture)) return Cluster::barrel;
    if (texture == 0x3ec64b45u && listed(smokeNodes)) return Cluster::smoke;
    if (texture == 0x934d4e5eu && listed(steamNodes)) return Cluster::steam;
    if (texture == 0x40dee0f2u) {
        if (listed(pitNodes) || listed(altarNodes)) return Cluster::pit;
        if (listed(torchNodes)) return Cluster::torch;
    }
    return Cluster::none;
}
inline unsigned layerCount(Cluster kind)
{
    switch (kind) {
    case Cluster::smoke: return 12;
    case Cluster::steam: return 6;
    case Cluster::vent: return 3;
    case Cluster::splash: return 4;
    case Cluster::pit: return 16;
    case Cluster::torch: return 4;
    case Cluster::barrel: return 3;
    default: return 0;
    }
}
struct EffectClip {
    uint32_t texture{};
    unsigned row{}, fps{};
    explicit operator bool() const { return fps != 0; }

    template<class Vertex>
    void map(Vertex* quad, float age, uint32_t seed) const
    {
        // The birth seed is stable even when older particles leave the ring.
        const unsigned frame = (unsigned(std::max(0.f,age)*fps) + (seed >> 28)) & 15;
        const float u = (frame*32 + .5f) / 512.f, v = (row*32 + .5f) / (32.f*effectRows);
        for (int i=0; i<4; ++i) {
            quad[i].u = u + quad[i].u * (31.f/512.f);
            quad[i].v = v + quad[i].v * (31.f/(32.f*effectRows));
        }
    }
};
struct PlumeRule {
    uint32_t label;
    EffectClip clip;
    unsigned layers;
    bool jet{};
};
PlumeRule preparePlume(uint32_t label, uint32_t texture);
EffectClip prepareEffect(uint32_t texture);
// Quads arrive in the dynamic stream as XYZ, BGRA and UV.
bool draw_quads(GpuVertexBuffer* buffer, unsigned first, unsigned count, Atlas atlas = Atlas::original);
enum class Shape { Quads, Triangles, Lines };
bool draw_stream(Shape shape, GpuVertexBuffer* buffer, unsigned first, unsigned stride, unsigned primitives);
bool draw_triangles(const void* vertices, unsigned triangles);
inline const uint16_t* quad_indices(unsigned count)
{
    if (!count || count > 16384)
        return nullptr;
    static std::vector<uint16_t> indices;
    for (unsigned i = indices.size() / 6; i < count; ++i) {
        const unsigned base = i * 4;
        for (unsigned corner : {0, 1, 2, 2, 3, 0})
            indices.push_back(static_cast<uint16_t>(base + corner));
    }
    return indices.data();
}
void finish_layer();

inline unsigned divisor() {
#ifdef IPAD_MIST_COMPARE
    if (ventTest==VentTest::half) return 2;
    if (ventTest==VentTest::quarter) return 4;
#endif
    return mode == Mode::quarter ? 4 : mode == Mode::half ? 2 : 1; }
inline const char* name()
{
    return mode == Mode::limited   ? "limited"
           : mode == Mode::full    ? "full"
           : mode == Mode::half    ? "half"
           : mode == Mode::quarter ? "quarter"
                                   : "off";
}

// Limit the angular size of transparent quads near the camera. The two
// axes share one scale so UVs, winding and aspect ratio stay unchanged.
inline float scale(const std::array<float, 3>& camera, float x, float y, float z, float halfWidth, float halfHeight, bool dam = false)
{
    ++sprites;
    const float dx = x - camera[0], dy = y - camera[1], dz = z - camera[2];
    const float d2 = dx * dx + dy * dy + dz * dz;
    const float extent2 = halfWidth * halfWidth + halfHeight * halfHeight;
    // The seven simultaneous dam jets overlap even outside the ordinary
    // near-camera fade. Limit their projected radius without a hard pop.
    if (dam && mode == Mode::limited) {
        constexpr float ratio = 0.065f;
        if (extent2 <= d2 * ratio * ratio) return 1.f;
        ++oversized;
        return ratio * std::sqrt(d2 / extent2);
    }
    constexpr float maxRatio = 0.16f;
    if (d2 >= 240.f * 240.f || extent2 <= d2 * maxRatio * maxRatio)
        return 1.f;
    ++oversized;
    if (mode != Mode::limited && !(limitReduced && divisor() > 1))
        return 1.f;
    // Fade back to the original size from 10 to 20 feet.
    const float distance = std::sqrt(d2);
    const float cap = distance * maxRatio / std::sqrt(extent2);
    const float fade = distance > 120.f ? (distance - 120.f) / 120.f : 0.f;
    return cap + (1.f - cap) * fade;
}
} // namespace render::mobile_particles
