#pragma once
extern "C" [[noreturn]] void board_restart(void);

namespace openosc {
// A real reset lets go of this board's power hold: the program starts over instead (board.c).
struct SystemReset {
    [[noreturn]] static void now() { board_restart(); }
};
} // namespace openosc
