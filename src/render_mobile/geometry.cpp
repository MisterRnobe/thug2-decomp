#include "geometry.h"
#ifdef IPAD_POSITION16
#include "position16.h"
#endif
#include <cstring>

namespace render::mobile {
bool Page::append(const MeshView& m, Range& result)
{
    if (m.count < 3 || m.count > capacity - vertex_count() || m.strip.size() < 3 || m.stride < 12 ||
        m.colour > m.stride - 4 || m.uv > m.stride - 8 || m.count > m.bytes.size() / m.stride)
        return false;
    for (auto i : m.strip)
        if (i >= m.count)
            return false;
    const auto first = static_cast<unsigned>(indices.size());
    const unsigned base = vertex_count();
    // Strip joins still change parity even when the triangle is degenerate.
    for (unsigned i = 2; i < m.strip.size(); i++) {
        const auto a = m.strip[i - 2], b = m.strip[i - 1], c = m.strip[i];
        if (a == b || b == c || a == c)
            continue;
        indices.push_back(base + ((i & 1) ? b : a));
        indices.push_back(base + ((i & 1) ? a : b));
        indices.push_back(base + c);
    }
    if (indices.size() == first)
        return false;
    const auto tail = vertices.size();
    vertices.resize(tail + m.count);
    for (unsigned i = 0; i < m.count; ++i) {
        auto& dst = vertices[tail + i];
        const auto* src = m.bytes.data() + i * m.stride;
        std::memcpy(dst.position, src, 12);
#ifdef IPAD_POSITION16
        // Reject the whole mesh before publication. The caller retains the
        // float strip path, even if an earlier page prefix was released.
        for (float x : dst.position) {
            const float q = std::round(x*16.f);
            if (!(q >= -1048576.f && q < 1048576.f)) {
                ++position16::rejected;
                vertices.resize(tail);
                indices.resize(first);
                return false;
            }
        }
#endif
        std::memcpy(&dst.bgra, src + m.colour, 4);
        std::memcpy(dst.uv, src + m.uv, 8);
    }
    result = {first, static_cast<unsigned>(indices.size() - first)};
    return true;
}
} // namespace render::mobile
