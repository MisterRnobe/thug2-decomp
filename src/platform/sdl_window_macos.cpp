#include "platform/sdl_window.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "platform/platform_config.h"

#include "platform/run_log.h"

#include "platform/process_flags.h"
#include "platform/sdl_events.h"

namespace sys {
namespace {
SDL_Window* window{};
bool windowed = true;
ClientSize size{};

void window_event(SDL_Event* event)
{
    if (!window || event->type < SDL_EVENT_WINDOW_FIRST || event->type > SDL_EVENT_WINDOW_LAST ||
        event->window.windowID != SDL_GetWindowID(window)) {
        return;
    }
    switch (event->type) {
    case SDL_EVENT_WINDOW_FOCUS_GAINED: set_app_active(true); break;
    case SDL_EVENT_WINDOW_FOCUS_LOST: set_app_active(false); break;
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN: windowed = false; break;
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN: windowed = true; break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        size = {event->window.data1, event->window.data2};
        break;
    default: break;
    }
}
} // namespace

SDL_Window* create_sdl_window(WindowApi api)
{
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        return nullptr;
    }
    windowed = build_info::fetch_flag(build_info::kGraphics, "Windowed", true);
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#ifdef THUG2_IOS_LEGACY
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 16);
    flags = SDL_WINDOW_OPENGL;
#endif
    if (!windowed) flags |= SDL_WINDOW_FULLSCREEN;
    if (api == WindowApi::kVulkan) {
        if (!SDL_GetHint(SDL_HINT_VULKAN_LIBRARY)) {
            if (const char* base = SDL_GetBasePath()) {
                const std::string library = std::string(base) + "libMoltenVK.dylib";
                if (SDL_GetPathInfo(library.c_str(), nullptr)) {
                    SDL_SetHint(SDL_HINT_VULKAN_LIBRARY, library.c_str());
                }
            }
        }
        if (const char* library = SDL_GetHint(SDL_HINT_VULKAN_LIBRARY)) {
            get_log("Vulkan library: %s", library);
        }
        flags |= SDL_WINDOW_VULKAN;
    } else if (api == WindowApi::kMetal) {
        flags |= SDL_WINDOW_METAL;
    }
    const int pixels_x = build_info::get_int(build_info::kGraphics, "ResolutionX", 1600);
    const int pixels_y = build_info::get_int(build_info::kGraphics, "ResolutionY", 900);
    const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
    const float density = mode && mode->pixel_density > 0 ? mode->pixel_density : 1.0f;
    const int width = std::lround((pixels_x > 0 ? pixels_x : 1600) / density);
    const int height = std::lround((pixels_y > 0 ? pixels_y : 900) / density);
    window = SDL_CreateWindow("Tony Hawk's Underground 2", std::max(width, 1), std::max(height, 1), flags);
    if (window) {
        SDL_SetWindowMinimumSize(window, 320, 240);
        SDL_GetWindowSizeInPixels(window, &size.width, &size.height);
        set_app_active((SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0);
        os_layer::register_event_handler(window_event);
        keep_text_input();
    }
    return window;
}

SDL_Window* sdl_window() { return window; }
SDL_Window* sdl_window_by_id(uint32_t id) { return SDL_GetWindowFromID(id); }
bool& get_windowed() { return windowed; }
int& get_window_width() { return size.width; }
int& get_window_height() { return size.height; }
ClientSize apply_window_settings()
{
    if (window) {
        SDL_GetWindowSizeInPixels(window, &size.width, &size.height);
    }
    return size;
}
void keep_text_input()
{
#ifdef THUG2_IOS_LEGACY
    return; // Starting text input here would cover the game with the software keyboard.
#endif
    if (window && !SDL_TextInputActive(window)) {
        SDL_StartTextInput(window);
    }
}

} // namespace sys
