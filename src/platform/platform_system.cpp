// The Win32 platform layer's system side: see platform_system.h.

#include "platform/platform_system.h"

#include <cstdint>
#include <cstring>
#include <array>
#include <span>

#include "base/core/checked_index.h"
#include "base/core/no_destroy.h"
#include "base/maths/rect.h"

namespace os_layer {

constexpr std::size_t kVolumeNameSize = 0x100;

namespace {

// NOT ORIGINAL grouping - platform_system.cpp's state (the original's globals). Made on first use, never destroyed
// (platform_system_state()).
struct PlatformSystemState {
    int frame_top_{1};
    char cd_drive_slash_{};
    char cd_drive_colon_{};
    int frame_left_{};
    char cd_drive_letter_{};
};

PlatformSystemState& platform_system_state()
{
    static core::NoDestroy<PlatformSystemState> state;
    return state.get();
}

// The CD's drive letter and the ':' / '\' kept with it.
char& cd_drive_letter() { return platform_system_state().cd_drive_letter_; }
char& cd_drive_colon() { return platform_system_state().cd_drive_colon_; }
char& cd_drive_slash() { return platform_system_state().cd_drive_slash_; }

// How far the window's frame reaches left of / above its inside (negated AdjustWindowRect's left / top).
int& get_frame_left() { return platform_system_state().frame_left_; }
int& frame_top() { return platform_system_state().frame_top_; }

} // namespace

// 0x005F5740
char find_cd_drive(const char* volume)
{
    cd_drive_colon() = ':';
    std::array<char, 4> root = {{'A', ':', '\\', 0}};
    // (Drives left over when the letters run out count as found: the letter kept from before is given back.)
    DWORD drives = GetLogicalDrives();
    if (drives != 0U) {
        for (char letter = 'A'; letter <= 'Z'; ++letter) {
            if ((drives & 1) != 0U) {
                core::at(root, 0) = letter;
                std::array<char, kVolumeNameSize> name{};
                DWORD serial = 0;
                if (GetDriveTypeA(root.data()) == DRIVE_CDROM &&
                    (GetVolumeInformationA(root.data(), name.data(), sizeof(name), &serial, nullptr, nullptr, nullptr,
                                           0) != FALSE) &&
                    std::strcmp(name.data(), volume) == 0) {
                    cd_drive_letter() = letter;
                    break;
                }
            }
            drives >>= 1;
            if (drives == 0U) {
                break;
            }
        }
    }
    cd_drive_slash() = '\\';
    if (drives == 0U) {
        cd_drive_letter() = 0;
    }
    return cd_drive_letter();
}

// 0x005F5860
HWND create_game_window(const char* class_name, const char* title, maths::PixelPoint at, maths::PixelSize size,
                        WNDPROC window_proc, HINSTANCE instance, int icon, bool full_screen)
{
    const auto width = size.width;
    const auto height = size.height;
    auto x = at.x;
    auto y = at.y;
    WNDCLASSEXA window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_CLASSDC;
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    if (icon != 0) {
        window_class.hIcon = LoadIconA(instance, MAKEINTRESOURCEA(icon & 0xFFFF));
    }
    window_class.lpszClassName = class_name;
    RegisterClassExA(&window_class);
    DWORD ex_style = 0;
    DWORD style = 0;
    int frame_width = 0;
    int frame_height = 0;
    if (!full_screen) {
        // The frame around a width x height inside; centred when x / y are -1.
        style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
        RECT rect = {.left = 0, .top = 0, .right = width, .bottom = height};
        AdjustWindowRect(&rect, style, FALSE);
        frame_width = rect.right - rect.left;
        frame_height = rect.bottom - rect.top;
        get_frame_left() = -rect.left;
        frame_top() = -rect.top;
        if (x == -1) {
            x = (GetSystemMetrics(SM_CXSCREEN) - frame_width) / 2;
        }
        if (y == -1) {
            y = (GetSystemMetrics(SM_CYSCREEN) - frame_height) / 2;
        }
    } else {
        style = WS_POPUP;
        ex_style = WS_EX_TOPMOST;
        x = y = 0;
        frame_width = GetSystemMetrics(SM_CXSCREEN);
        frame_height = GetSystemMetrics(SM_CYSCREEN);
    }
    SetLastError(0);
    return CreateWindowExA(ex_style, class_name, title, style, x, y, frame_width, frame_height, nullptr, nullptr, instance,
                           nullptr);
}

} // namespace os_layer
