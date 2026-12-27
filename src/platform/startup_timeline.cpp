// NOT ORIGINAL - (round FEHOME3) the start-up's timeline: see startup_timeline.h.

#include "platform/startup_timeline.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <SDL3/SDL_thread.h>
#include <SDL3/SDL_timer.h>
#endif

#include <array>
#include <atomic>
#include <cstdint>
#include <string>

#include "base/core/format.h"
#include "platform/run_log.h"

namespace startup_timeline {

namespace {

std::atomic<bool>& over()
{
    static std::atomic<bool> done{false};
    return done;
}

#ifdef _WIN32
uint64_t as_ticks(const FILETIME& time)
{
    return (static_cast<uint64_t>(time.dwHighDateTime) << 32U) | time.dwLowDateTime;
}

using ThreadId = DWORD;
#else
using ThreadId = SDL_ThreadID;
#endif

// What the main thread did with files since the last mark (its own thread's alone: no lock).
struct Files {
    ThreadId thread = 0; // the first to mark
    int opened = 0;
    int64_t open_ticks = 0;
    int64_t read_ticks = 0;
};

Files& files()
{
    static Files since;
    return since;
}

#ifdef _WIN32
int64_t counter()
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return now.QuadPart;
}

double milliseconds(int64_t ticks)
{
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    constexpr double kMillisecondsPerSecond = 1000.0;
    return static_cast<double>(ticks) * kMillisecondsPerSecond / static_cast<double>(frequency.QuadPart);
}

ThreadId current_thread() { return GetCurrentThreadId(); }
#else
int64_t counter() { return static_cast<int64_t>(SDL_GetTicksNS()); }
double milliseconds(int64_t ticks) { return static_cast<double>(ticks) * 1.0e-6; }
ThreadId current_thread() { return SDL_GetCurrentThreadID(); }
#endif

bool main_thread() { return files().thread == current_thread(); }

// " (files since the last: 312 opened in 40 ms, read in 25 ms)", once it is worth a word; counted from here again.
std::string files_since()
{
    if (files().thread == 0) {
        files().thread = current_thread();
    }
    if (!main_thread()) {
        return {};
    }
    const Files since = files();
    files() = {.thread = since.thread};
    constexpr double kWorthAWord = 5.0;
    const double open = milliseconds(since.open_ticks);
    const double read = milliseconds(since.read_ticks);
    if (open + read < kWorthAWord) {
        return {};
    }
    std::array<char, 128> text{};
    text::format_to(text, " (files since the last: %d opened in %.0f ms, read in %.0f ms)", since.opened, open, read);
    return text.data();
}

} // namespace

double seconds_since_launch()
{
#ifdef _WIN32
    constexpr double kTicksPerSecond = 1.0e7; // FILETIME: 100 ns
    FILETIME created{};
    FILETIME exited{};
    FILETIME kernel{};
    FILETIME user{};
    if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user) == 0) {
        return 0.0;
    }
    FILETIME now{};
    GetSystemTimePreciseAsFileTime(&now);
    const uint64_t from = as_ticks(created);
    const uint64_t to = as_ticks(now);
    return to > from ? static_cast<double>(to - from) / kTicksPerSecond : 0.0;
#else
    return static_cast<double>(SDL_GetTicksNS()) * 1.0e-9;
#endif
}

void mark(const char* what)
{
    if (!over().load()) {
        get_log("start-up: %.2f s - %s%s", seconds_since_launch(), what, files_since().c_str());
    }
}

void mark(const char* what, const char* detail)
{
    if (!over().load()) {
        get_log("start-up: %.2f s - %s %s%s", seconds_since_launch(), what, detail != nullptr ? detail : "",
                files_since().c_str());
    }
}

void finish(const char* what)
{
    if (!over().exchange(true) && what != nullptr) {
        get_log("start-up: %.2f s - %s (the start-up over)", seconds_since_launch(), what);
    }
}

bool finished() { return over().load(); }

FileTimer::FileTimer(FileWork work) : work_(work)
{
    if (!over().load(std::memory_order_relaxed) && main_thread()) {
        from_ = counter();
    }
}

FileTimer::~FileTimer()
{
    if (from_ == 0) {
        return;
    }
    const int64_t took = counter() - from_;
    if (work_ == FileWork::kOpen) {
        ++files().opened;
        files().open_ticks += took;
    } else {
        files().read_ticks += took;
    }
}

} // namespace startup_timeline
