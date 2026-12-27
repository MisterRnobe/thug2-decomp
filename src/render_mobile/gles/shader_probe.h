#pragma once
#ifdef IPAD_SHADER_TRACE
#include "jump_trace.h"
#include <SDL3/SDL.h>
#include <unordered_set>
#include <vector>

// Single rendering context. Keep the trace in memory until the route ends.
// Times are host-side durations, with no extra GL synchronization.
namespace render::gles::shader_probe {
enum Kind { compile, link, use, upload, first, repeat, state, kinds };
struct Frame {
    unsigned tick{}, calls[kinds]{};
    Uint64 ns[kinds]{};
};
struct Event {
    unsigned tick, id;
    Kind kind;
    const char* name;
    Uint64 ns;
};
inline std::vector<Event> events;
inline std::vector<Frame> frames;
inline std::unordered_set<unsigned> drawn;
inline unsigned program{};
inline bool used{}, done{};
inline Frame frame;

inline Kind select(unsigned id)
{
    if (program != id) {
        program = id;
        used = drawn.contains(id);
    }
    return use;
}
inline Kind relink(unsigned id)
{
    drawn.erase(id);
    if (program == id) used = false;
    return link;
}
inline Kind draw()
{
    if (used) return repeat;
    drawn.insert(program);
    used = true;
    return first;
}
struct Timer {
    Kind kind;
    const char* name;
    unsigned id;
    Uint64 start;
    Timer(Kind k, const char* n, unsigned object) : kind(k), name(n), id(object), start(SDL_GetTicksNS()) {}
    ~Timer()
    {
        if (done) return;
        const auto elapsed = SDL_GetTicksNS() - start;
        ++frame.calls[kind];
        frame.ns[kind] += elapsed;
        if (kind == first || kind == compile || kind == link || elapsed >= 1000000)
            events.push_back({trace::tick, id, kind, name, elapsed});
    }
};
inline void present(unsigned tick)
{
    if (done) return;
    if (tick && frames.empty()) frames.reserve(trace::cityEnd + 1);
    frame.tick = tick;
    if (tick) frames.push_back(frame);
    frame = {};
}
inline void report()
{
    done = true;
    static constexpr const char* names[] = {"compile","link","use","upload","first","repeat","state"};
    for (const auto& e : events)
        SDL_Log("shader_event %u %u %s %s %.4f", e.tick, e.id, names[e.kind], e.name, e.ns * 1e-6);
    for (const auto& f : frames) {
        char line[320]{};
        size_t pos = 0;
        for (unsigned k = 0; k < kinds; ++k)
            pos += SDL_snprintf(line + pos, sizeof(line) - pos, " %u %.4f", f.calls[k], f.ns[k] * 1e-6);
        SDL_Log("shader_frame %u%s", f.tick, line);
    }
}
} // namespace render::gles::shader_probe

// Standalone calls only. All arguments used for IDs are simple GL names.
#define IPAD_TIMED_GL(kind, id, func, ...) (::render::gles::shader_probe::Timer(::render::gles::shader_probe::kind, #func, id), func(__VA_ARGS__))
#define IPAD_TIMED_CURRENT(kind, func, ...) IPAD_TIMED_GL(kind, ::render::gles::shader_probe::program, func, __VA_ARGS__)
#define glCompileShader(id) IPAD_TIMED_GL(compile, id, glCompileShader, id)
#define glGetShaderiv(id, ...) IPAD_TIMED_GL(compile, id, glGetShaderiv, id, __VA_ARGS__)
#define glLinkProgram(id) IPAD_TIMED_GL(relink(id), id, glLinkProgram, id)
#define glGetProgramiv(id, ...) IPAD_TIMED_GL(link, id, glGetProgramiv, id, __VA_ARGS__)
#define glUseProgram(id) IPAD_TIMED_GL(select(id), id, glUseProgram, id)
#define glDrawElements(...) IPAD_TIMED_CURRENT(draw(), glDrawElements, __VA_ARGS__)
#define glDrawArrays(...) IPAD_TIMED_CURRENT(draw(), glDrawArrays, __VA_ARGS__)
#define glTexImage2D(...) IPAD_TIMED_CURRENT(upload, glTexImage2D, __VA_ARGS__)
#define glBufferData(...) IPAD_TIMED_CURRENT(upload, glBufferData, __VA_ARGS__)
#define glBufferSubData(...) IPAD_TIMED_CURRENT(upload, glBufferSubData, __VA_ARGS__)
#define glBindTexture(...) IPAD_TIMED_CURRENT(state, glBindTexture, __VA_ARGS__)
#define glVertexAttribPointer(...) IPAD_TIMED_CURRENT(state, glVertexAttribPointer, __VA_ARGS__)
#define glBindBuffer(...) IPAD_TIMED_CURRENT(state, glBindBuffer, __VA_ARGS__)
#endif
