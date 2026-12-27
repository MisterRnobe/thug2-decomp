// NOT ORIGINAL - see test_workspace.h.

#include "platform/test_workspace.h"

#include <SDL3/SDL_filesystem.h>


#include <cstddef>
#include <string>

#include "platform/process_flags.h"
#include "platform/sdl_events.h"

namespace platform {

namespace {

struct BatchEnd {
    bool asked = false;
    int code = 0;
};
BatchEnd& batch_end()
{
    static BatchEnd end;
    return end;
}

bool marker_beside_exe()
{
    const char* base = SDL_GetBasePath();
    return base && SDL_GetPathInfo((std::string(base) + "thug2-decomp-always-muted").c_str(), nullptr);
}

} // namespace

bool test_workspace()
{
    static const bool marked = marker_beside_exe() || batch_run();
    return marked;
}

bool batch_run()
{
    // (the command line as it started: -relit-bake <level>, a word of its own)
    static const bool batch = [] {
        const std::string& line = sys::startup_command_line();
        const std::size_t at = line.find("-relit-bake ");
        return at != std::string::npos && (at == 0 || line.at(at - 1) == ' ' || line.at(at - 1) == '"');
    }();
    return batch;
}

void end_batch_run(int code)
{
    BatchEnd& end = batch_end();
    if (!end.asked) {
        end.asked = true;
        end.code = code;
        os_layer::request_quit();
    }
}

int batch_exit_code() { return batch_end().code; }

} // namespace platform
