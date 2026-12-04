#pragma once
#include <cstdint>

namespace openosc::usb {
// This device has one clock, and USB runs from its own 48 MHz oscillator.
struct ClockPolicy {
    static constexpr uint32_t Mode = 0;
    static constexpr bool allows(uint32_t) { return true; }
};
} // namespace openosc::usb
