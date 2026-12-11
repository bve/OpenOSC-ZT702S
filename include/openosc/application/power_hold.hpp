#pragma once
#include "openosc/input/gestures.hpp"
#include <cstdint>

namespace openosc {
// The REL/Power hold that powers off, as the factory's KEY4 (703S poll 080459F4 / 706S 08046390):
// the progress box shows after the first 500 ms interval (KeyGestures::PowerCommitMs, where a release
// stops being REL) and fills until the fourth (~2 s), where the long press powers off. Released in
// between: nothing happens. A hold setting shorter than 1 s shortens REL's window with it (commitMs).
struct PowerHold {
    static constexpr uint32_t ShowMs = KeyGestures::PowerCommitMs, OffMs = KeyGestures::LongHoldMs;
    static_assert(OffMs > ShowMs);
    // REL's tap window for a hold setting: half the hold, at most the factory's 500 ms (0.5 s: 250 ms,
    // still longer than a tap on the carbon contacts). The progress shows from its end.
    static constexpr uint32_t commitMs(uint32_t off) { return off / 2 < ShowMs ? off / 2 : ShowMs; }
    // 0..100 while shown, -1 when not. off: the hold setting (Preferences::holdMs); show: commitMs(off).
    static int percent(bool holding, uint32_t elapsed, uint32_t off = OffMs, uint32_t show = ShowMs) {
        if (!holding || elapsed < show) return -1;
        return elapsed >= off ? 100 : int((elapsed - show) * 100 / (off - show));
    }
};
} // namespace openosc
