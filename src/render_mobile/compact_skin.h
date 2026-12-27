#pragma once
#include "skin.h"
#include <cstddef>
#ifdef IPAD_GPU_SKIN
#include <atomic>
#endif

namespace render::mobile::compact_skin {
// One allocation owned by MeshRef. Hot records are contiguous, followed by
// normals for the compatibility path. The number of UV sets is the immutable
// value saved at load time, not the current material's pass count.
template<unsigned UV>
struct Record {
    float position[3];
    uint32_t bgra;
    float uv[UV];
    uint8_t bones[4];
    float weights[3];
};
static_assert(sizeof(Record<2>) == 40 && sizeof(Record<8>) == 64);
static_assert(offsetof(SkinSource, bgra) == 24 && offsetof(SkinSource, bones) == 60);

inline constexpr unsigned stride(unsigned sets) { return sets == 1 ? 40 : 64; }
inline constexpr unsigned size(unsigned count, unsigned sets) { return count * (stride(sets) + 12); }
inline constexpr unsigned allocation(unsigned count, unsigned sets)
{
#ifdef IPAD_SKIN_COMPARE
    return size(count, sets) + count * sizeof(SkinSource);
#elif defined(IPAD_GPU_SKIN)
    return size(count, sets) + sizeof(uint64_t);
#else
    return size(count, sets);
#endif
}

#ifdef IPAD_GPU_SKIN
// Immutable bind-pose data. Deep copies preserve the tag, even if an allocator
// later recycles the original address. The tag need not be naturally aligned.
inline void stamp(uint8_t* block, unsigned count, unsigned sets)
{
    static std::atomic<uint64_t> next{1};
    const auto tag = next.fetch_add(1, std::memory_order_relaxed);
    std::memcpy(block + size(count, sets), &tag, sizeof tag);
}
inline uint64_t version(const uint8_t* block, unsigned count, unsigned sets)
{
    uint64_t tag;
    std::memcpy(&tag, block + size(count, sets), sizeof tag);
    return tag;
}
#endif

inline void store(uint8_t* block, unsigned count, unsigned sets, unsigned i, const uint8_t* src)
{
    const unsigned step = stride(sets);
    auto* out = block + i * step;
    std::memcpy(out, src, 12);
    std::memcpy(out + 12, src + 24, step - 28);
    std::memcpy(out + step - 16, src + 60, 16);
    std::memcpy(block + count * step + i * 12, src + 12, 12);
#ifdef IPAD_SKIN_COMPARE
    std::memcpy(block + size(count, sets) + i * sizeof(SkinSource), src, sizeof(SkinSource));
#endif
}

template<class T>
T restore(const uint8_t* block, unsigned count, unsigned sets, unsigned i)
{
    static_assert(sizeof(T) == sizeof(SkinSource));
    T v{};
    auto* dst = reinterpret_cast<uint8_t*>(&v);
    const unsigned step = stride(sets);
    const auto* src = block + i * step;
    std::memcpy(dst, src, 12);
    std::memcpy(dst + 12, block + count * step + i * 12, 12);
    std::memcpy(dst + 24, src + 12, step - 28);
    std::memcpy(dst + 60, src + step - 16, 16);
    return v;
}
#ifdef IPAD_SKIN_COMPARE
inline bool enabled{}, verify{};
struct Counts {
    unsigned vertices{}, single{}, compact{}, checked{}, errors{};
    uint64_t nanos{};
};
inline Counts counts{};
#endif
}
