#pragma once

// Include last in the instrumented GLES translation units. These labels
// exist only in the optional sampler build and do not change the GL stream.
#ifdef IPAD_WAIT_TRACE
#include <atomic>
#include <mach/mach_time.h>
namespace render::gles::trace {
inline std::atomic<const char*> currentCall{};
static_assert(decltype(currentCall)::is_always_lock_free);
struct CallLabel {
    const char* name;
    uint64_t start;
    static inline uint64_t threshold{};
    static void record(const char* name, uint64_t elapsed);
    explicit CallLabel(const char* label) : name(label), start(mach_absolute_time())
    {
        currentCall.store(label, std::memory_order_relaxed);
    }
    ~CallLabel()
    {
        currentCall.store(nullptr, std::memory_order_relaxed);
        const auto elapsed = mach_absolute_time() - start;
        if (threshold && elapsed >= threshold) record(name, elapsed);
    }
};
} // namespace render::gles::trace

// The temporary lives through the call. Only wrap standalone GL statements.
#define THUG2_GL_SAMPLE(func, ...) (::render::gles::trace::CallLabel(#func), func(__VA_ARGS__))
#define glDrawElements(...) THUG2_GL_SAMPLE(glDrawElements, __VA_ARGS__)
#define glDrawArrays(...) THUG2_GL_SAMPLE(glDrawArrays, __VA_ARGS__)
#define glBindTexture(...) THUG2_GL_SAMPLE(glBindTexture, __VA_ARGS__)
#define glTexImage2D(...) THUG2_GL_SAMPLE(glTexImage2D, __VA_ARGS__)
#define glTexParameteri(...) THUG2_GL_SAMPLE(glTexParameteri, __VA_ARGS__)
#define glUseProgram(...) THUG2_GL_SAMPLE(glUseProgram, __VA_ARGS__)
#define glBufferData(...) THUG2_GL_SAMPLE(glBufferData, __VA_ARGS__)
#define glBufferSubData(...) THUG2_GL_SAMPLE(glBufferSubData, __VA_ARGS__)
#define glBindBuffer(...) THUG2_GL_SAMPLE(glBindBuffer, __VA_ARGS__)
#define glBindFramebuffer(...) THUG2_GL_SAMPLE(glBindFramebuffer, __VA_ARGS__)
#define glClear(...) THUG2_GL_SAMPLE(glClear, __VA_ARGS__)
#endif
