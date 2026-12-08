#pragma once
#include <cstdint>

namespace openosc::scope {
class FrameView;

// Equivalent time on this board (Capabilities::equivalentTimeNs, EquivalentTimeRule): the triggered
// records of a repetitive signal folded into one on a grid `ticks` times finer than the sample period,
// where ticks are the timers' 240 MHz in one period of the ADC's clock (7 at 34.3 MS/s: 4.17 ns a cell).
// The trigger edge's place within its sample period comes from TMR2: full timer clock, reset by TMR3's
// update, CH1 capturing the comparator's edge on PA0 in hardware: no interrupt latency. The gate takes the
// first edge after arming, so the capture flags are cleared at arm and an overcapture at the stamp means a
// second edge spoiled the value: that record is not folded. TMR2 is this module's alone.
//
// The fold lives in fixed storage: Cells of them, the trigger at the request's pretrigger share. It is
// whole once every cell has a point and every phase came in lately; until then, and whenever the phases
// stop coming (a signal locked to the sample clock), the capture publishes the plain records.
class Ets {
public:
    static constexpr uint32_t Cells = 2048, MaxTicks = 16;
    // From CaptureDma::start of a gated capture: the sample period in timer ticks (0: no folding), and
    // what the fold depends on; a change starts it over. `position`: the trigger's, in thousandths.
    static void configure(uint32_t ticks, int16_t level, bool rising, uint32_t position);
    static void arm();   // Gate armed: flags cleared, TMR2 running.
    static void stamp(); // Gate's trigger edge: latch the phase.
    // A published triggered record folds in. True when the fold is whole: render() may take its place.
    static bool fold(const FrameView &frame);
    // The fold as a record's points (holes take their neighbour's): Cells bytes. The index of the trigger.
    static uint32_t render(uint8_t *points);
private:
    static void clear();
};
} // namespace openosc::scope

