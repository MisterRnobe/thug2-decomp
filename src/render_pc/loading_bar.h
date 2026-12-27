#pragma once

#include <cstdint>
#include <array>

#include "base/maths/x87.h"

namespace render {

// Work out the loading bar's colours from its settings: the gradient's end colours, its width in pixels, the
// border colour, and the per-pixel gradient table.
void update_loading_bar_colors();

// 0x004B6FF0: the loading screen's frame, a periodic callback (0x004B7400 starts it, every 29 ms, on the timer
// thread): with the loading screen up (0x00786D04) and the timer's id set (0x00786D08), under the loading screen's
// lock (0x007052AC): the picture (0x004B6CD0), the bar filled by time (0x007052A0 seconds a tick added to 0x007052A4,
// of 0x007052A8), the loading console's panel (not original - gfx/loading_console.h), presented.
void draw_loading_screen_frame(uint32_t id);

// The loading bar alone (0x004B6FF0's middle): its time set to `elapsed` seconds and the bar drawn by it over what the
// scene holds (its frame, the gradient, the part not reached yet; nothing over a level select picture) - inside a scene,
// with the loading screen's lock. (Also the cover over a level's first frames: render_pc/load_cover.h.)
void draw_progress_bar(maths::X87 elapsed);

// The bar's settings: position, size (width, height), border, and the three colours (r, g, b, 0x80).

} // namespace render
