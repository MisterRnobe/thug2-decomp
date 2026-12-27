#pragma once
namespace render::gles::layer_cpu {
inline bool enabled = true;
inline struct Counts {
    unsigned invalidations{}, skipped{}, draws{}, sameLayout{}, bytes{};
} counts;
}
