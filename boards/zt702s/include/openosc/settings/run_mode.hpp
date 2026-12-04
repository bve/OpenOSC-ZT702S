#pragma once
#include <cstdint>

namespace openosc {
// The ZT702S runs its factory clock only: 240 MHz, the ADC clocked by TMR3 at 34.3 MHz at most (7 timer ticks).
// Four DMA channels read the pins in time at 48 MHz too, but the ADC does not follow: whole stretches of its codes are then
// off by tens (measured with the zero line moved over the screen). At 34.3 MHz it is as straight as at 24. The three profiles OpenOSC's settings know are this one.
struct RunMode {
    uint32_t coreHz, pllN, adcDivider, flashLatency;
    constexpr uint32_t maximumSampleRate() const { return coreHz / adcDivider; }
};
inline constexpr RunMode RunModes[] = {{240000000, 96, 7, 0}, {240000000, 96, 7, 0}, {240000000, 96, 7, 0}};
inline constexpr uint32_t RunModeCount = sizeof RunModes / sizeof RunModes[0];
inline constexpr uint32_t OverclockedRunMode = 2;
inline constexpr uint32_t MaximumSampleRate = RunModes[0].maximumSampleRate();
constexpr uint32_t adcDividerAt(uint32_t) { return RunModes[0].adcDivider; }
} // namespace openosc
