#pragma once
#include "platform/arch.h"
namespace island::walk_cache {
// Shared by the diagnostic camera, route driver and opaque world pass.
inline bool enabled, timed;
inline int hospitalView = -1; // BO.hospital diagnostic, eight headings around the street
inline bool costRequested, hideParticles;
inline unsigned sweep, step, nearPlane, biasUnits;
inline bool harbor, benchmark, detail, auditing;
enum Probe : unsigned { control, lateOff, decalsOff, layersOff, shadowsOff, farOff, constant, tiny, nearLate, farLate,
    noOffset, lateBias, opaqueBias, farBias, shared, separate, lateNonBias, lateFlat, lateBlend, late80, late100 };
inline Probe probe=control;
inline float moveX, moveZ;
inline unsigned lap, slot, hits, misses, verified, differences, grouped, saved, poses;
inline void begin(unsigned l){
    lap=l;
    timed=enabled;
    hits=misses=verified=differences=grouped=saved=poses=0;
}
}
