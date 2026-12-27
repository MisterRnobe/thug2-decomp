// The Apple backends draw loading screens in the game surface. No external
// splash or layered board window owns the screen or delays the simulation.
#include "platform/board_wipe.h"
#include "platform/boot_splash.h"

namespace boot_splash {
void finish() {}
void keep_until_menu() {}
void level_shown() {}
bool up() { return false; }
bool hides_messages() { return false; }
}

namespace board_wipe {
void next(std::optional<Board>, bool) {}
Board next_board() { return {}; }
void cover(Picture) {}
void last_stage() {}
void open() {}
void drop() {}
bool closed() { return false; }
bool over() { return true; }
double seconds_gone() { return 0; }
}
