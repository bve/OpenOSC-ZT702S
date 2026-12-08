#pragma once
#include <cstdint>

namespace openosc::scope {
class FrameView;

// Equivalent time on this board (Capabilities::equivalentTimeNs, EquivalentTimeRule): the triggered
// records of a repetitive signal folded into one on a grid `ticks` times finer than the sample period,
// where ticks are the timers' 240 MHz in one period of the ADC's clock (7 at 34.3 MS/s: 4.17 ns a cell).
//
// Where a record's samples lie on that grid comes from one number, TMR2's capture of the comparator's edge
// on PA0. TMR2 counts the full timer clock from the capture's launch, started by TMR3 so that it stays in
// step with the ADC's clock, over a whole number of sample periods. When the gate arms, the capture reads
// TMR2 beside the lanes' timer and the DMA's count (reference()): from then on a count of TMR2 is a sample
// of the ring and a place within its period, both from the same number. Nothing is taken from the data:
// a sample that falls on the edge cannot land a period off, and other edges near the trigger's do no harm.
// The edge kept is the first after the arming, the gate's own: TMR9, started by TMR2's first capture, counts
// on from it, whatever edges follow before the gate's handler runs. TMR2 and TMR9 are this module's alone.
//
// The fold lives in fixed storage: Cells of them, the trigger at the request's pretrigger share. It is
// whole once every cell has a point and every phase came in lately; until then, and whenever the phases
// stop coming (a signal locked to the sample clock), the capture publishes the plain records.
class Ets {
public:
    static constexpr uint32_t Cells = 2048, MaxTicks = 16, Lanes = 4;
    // From CaptureDma::start of a gated capture on four lanes: the sample period in timer ticks (0: no
    // folding), and what the fold depends on; a change starts it over. `position`: the trigger's, in thousandths.
    static void configure(uint32_t ticks, int16_t level, bool rising, uint32_t position);
    static bool active();
    static void run(); // The capture is launched, TMR3 runs: TMR2 starts with its next period.
    // Gate armed, the interrupts masked. `timer`: TMR2's count; `since`: the timer ticks then since the counted
    // lane's request of the group that made `written` samples. An impossible `since` leaves the record unfolded.
    static void reference(uint32_t timer, uint32_t since, uint64_t written);
    static void arm();   // Gate armed: the next edge is the one kept.
    static void stamp(); // Gate's trigger edge: TMR2's count at it.
    // A published triggered record folds in; `event`: the samples written when the gate's handler ran. True
    // when the fold is whole: render() may take its place.
    static bool fold(const FrameView &frame, uint64_t event);
    // The fold as a record's points (holes take their neighbour's): Cells bytes. The index of the trigger.
    static uint32_t render(uint8_t *points);
private:
    static void clear();
};
} // namespace openosc::scope
