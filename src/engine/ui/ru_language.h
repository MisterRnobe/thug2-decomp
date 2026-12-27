#pragma once

#include <cstdlib>
#include <string_view>
#include "engine/sys/game_config.h"

namespace ru_ui {
// The character map is fixed when fonts load. Language changes require restart.
inline bool enabled()
{
#ifdef __APPLE__
    static const bool russian = [] {
        const char* override_code = std::getenv("THUG2_UI_LANGUAGE");
        return override_code ? std::string_view(override_code) == "ru" : game_config::language_code() == "ru";
    }();
    return russian;
#else
    return false;
#endif
}
}
