#pragma once
namespace render::mobile::geometry_cpu {
#ifdef IPAD_GEOMETRY_CPU_COMPARE
inline bool enabled = true;
inline struct Counts {
    unsigned submitted{}, bypassed{}, batches{}, direct{}, indices{}, borrowed{};
} counts;
#else
inline constexpr bool enabled = true;
#endif
}
