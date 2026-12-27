#pragma once
#ifdef IPAD_ORDER_PROBE
#include "render_mobile/geometry.h"
#include "residency_probe.h"
#include <cmath>

namespace render::mobile::order_probe {
struct Frame {
    unsigned adjacent{}, regional{}, splits{}, measured{}, draws{}, eligible{}, strict{}, loose{}, ceiling{};
};
inline Frame current{};

// Each entry represents one already merged draw, never an individual mesh.
// Tag a submission *after* enqueue: it may have flushed the preceding draw.
struct Probe {
    struct Key {
        Material material;
        unsigned page;
        bool operator==(const Key&) const = default;
    };
    struct Batch {
        Key key;
        unsigned bucket, run, segment;
    };
    std::vector<Batch> history;
    unsigned run{}, segment{}, bucket{};
    bool pending{}, safe{};

    // A region owns a mesh by its centre. Count boundaries inside a
    // draw as well as boundaries between otherwise compatible pages.
    struct Cell {
        float x, z;
        bool operator==(const Cell&) const = default;
    };
    Cell first{}, last{}, previousCell{};
    Key previous{};
    bool adjacent{}, previousSafe{};
    unsigned cuts{};
    void begin()
    {
        history.clear();
        run = segment = bucket = 0;
        pending = safe = adjacent = false;
    }
    void tag(unsigned group, bool sortable, float x, float z)
    {
        constexpr float cellSize = 32.f / .0254f;
        Cell cell{std::floor(x / cellSize), std::floor(z / cellSize)};
        if (!pending) {
            first = cell;
            cuts = 0;
            bucket = group;
            safe = sortable;
        } else {
            cuts += last != cell;
            safe &= sortable && bucket == group;
        }
        last = cell;
        pending = true;
    }
    void draw(unsigned page, const Material& m)
    {
        if (!residency::active) return;
        ++current.draws;
        bool valid = pending && safe && m.writeDepth && m.blend == Blend::Replace;
        // Removing the page constraint cannot save more than one draw
        // per such boundary. Ignore vertex capacity for this upper bound.
        if (pending && adjacent && previous.page != page && previous.material == m) {
            ++current.adjacent;
            current.regional += previousSafe && valid && previousCell == first;
        }
        if (valid) {
            current.splits += cuts;
            ++current.measured;
        }
        previous = {m, page};
        previousCell = last;
        previousSafe = valid;
        adjacent = pending;
        pending = false;
        if (!valid) {
            ++run;
            ++segment;
            return;
        }
        ++current.eligible;
        Key key{m,page};
        for (auto it = history.rbegin(); it != history.rend(); ++it) {
            if (it->bucket != bucket || it->key != key) continue;
            ++current.ceiling;
            current.loose += it->segment == segment;
            current.strict += it->run == run;
            break;
        }
        history.push_back({key,bucket,run,segment});
    }
    void interrupt(bool staticLayers)
    {
        adjacent = false;
        ++run;
        if (!staticLayers) ++segment;
    }
};
inline Probe probe;
}
#endif
