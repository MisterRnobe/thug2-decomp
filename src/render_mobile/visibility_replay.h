#pragma once
#include <algorithm>
#include <bit>
#include <cstdint>
#include <vector>

namespace render::mobile {
// Diagnostic only. Compare the original index selection with the best
// case where no level meshes move. Neither result feeds the actual pass.
struct VisibilityReplay {
    std::vector<unsigned> emitted, original, sparse;
    std::vector<uint8_t> bytes;
    std::vector<uint32_t> words;

    void start(unsigned count)
    {
        emitted.clear();
        emitted.reserve(count);
        original.reserve(count);
        sparse.reserve(count);
        bytes.resize(count);
        words.resize((count + 31) / 32);
    }

    template<class Changed>
    void full_scan(Changed changed)
    {
        original.clear();
        std::fill(bytes.begin(), bytes.end(), 0);
        for (auto i : emitted)
            bytes[i] = 1;
        for (unsigned i = 0; i < bytes.size(); ++i)
            if (bytes[i] || changed(i))
                original.push_back(i);
    }

    void bit_scan()
    {
        sparse.clear();
        std::fill(words.begin(), words.end(), 0);
        for (auto i : emitted)
            words[i >> 5] |= uint32_t{1} << (i & 31);
        for (unsigned i = 0; i < words.size(); ++i)
            for (auto bits = words[i]; bits; bits &= bits - 1)
                sparse.push_back(i * 32 + std::countr_zero(bits));
    }
};
}
