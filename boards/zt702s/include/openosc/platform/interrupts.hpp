#pragma once
#include "stm32h7xx.h"

namespace openosc {
// The vectors are fixed (startup.c); only the timers' clock is asked for here.
class TimerClock {
  public:
    static uint32_t apb1() { return 240000000; }
    static uint32_t apb2() { return 240000000; }
};
} // namespace openosc
