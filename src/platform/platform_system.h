#pragma once

#include <windows.h>

#include <cstdint>
#include <span>
#include "base/maths/rect.h"

// The Win32 platform layer's system side (0x005F5740-0x005F5AF0): finding the game's CD, the game window (PartyMod's
// SDL window replaces it: platform/sdl_window.h) and the sound files' 4-bit ADPCM decoder.
namespace os_layer {

// 0x005F5740 (cdecl): the letter of the CD-ROM drive whose volume is called `volume` (0 if none). The letter,
// ':' and '\' are kept (0x007D6A34, 0x007D6A27, 0x007D6A25).
char find_cd_drive(const char* volume);

// 0x005F5860 (cdecl): the game window - its class `class_name` registered (with `window_proc` and the icon `icon`,
// none if 0), titled `title`. Windowed: a captioned window whose inside is width x height, at (x, y) (-1: centred
// on the screen). Full screen: a topmost popup over the whole screen. The cursor hidden. Returns the window (the
// original also kept it at 0x007D6A28 here; its caller keeps it now).
HWND create_game_window(const char* class_name, const char* title, maths::PixelPoint at, maths::PixelSize size,
                        WNDPROC window_proc, HINSTANCE instance, int icon, bool full_screen);

// (0x005F59D0 / 0x005F5A00, DirectSound made / released: the DirectSound backend's audio::Device open / close,
// audio_dsound/dsound_device.cpp.)

} // namespace os_layer
