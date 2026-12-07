// Equivalent-time sampling's composite record (ets.hpp). TMR2 measures where the gate's trigger
// edge lies within the ADC's sample period; every published triggered frame then lands its samples
// on a grid that much finer, and a repetitive signal fills the grid over a few rounds.
#include "openosc/acquisition/ets.hpp"
#include "openosc/acquisition/frame.hpp"
#include "at32.hpp"
#include <cstring>

namespace openosc::scope {
namespace {
using namespace at32;
constexpr uint32_t Invalid = ~0U;
constexpr uint32_t Skew = 2; // Timer ticks (4.17 ns each) from the ADC's sampling instant to the capture.
// A phase older than this many folded records is stale: seven come in within a few dozen records of a
// signal that is not locked to the sample clock.
constexpr uint32_t FreshRecords = 128;
constexpr int32_t Alone = 64; // Points (1.9 us at 34.3 MS/s) the trigger's edge has to itself.
constexpr int Hysteresis = 3;
uint32_t ticks_ = 0, base_ = Ets::Cells / 2, position_ = 500;
int16_t level_ = 0;
bool rising_ = true;
volatile uint32_t phase_ = Invalid;
int8_t bins_[Ets::Cells];
uint8_t seen_[Ets::Cells / 8];
uint32_t folded_[Ets::MaxTicks]; // The record count at each phase's last fold; 0: none yet.
uint32_t records_ = 0, filled_ = 0; // Folded records; cells that have a point.
} // namespace

void Ets::clear() {
    std::memset(bins_, 0, sizeof bins_);
    std::memset(seen_, 0, sizeof seen_);
    std::memset(folded_, 0, sizeof folded_);
    records_ = filled_ = 0;
    phase_ = Invalid;
}
void Ets::configure(uint32_t ticks, int16_t level, bool rising, uint32_t position) {
    if (ticks > MaxTicks) ticks = 0;
    if (ticks == ticks_ && level == level_ && rising == rising_ && position == position_) return;
    ticks_ = ticks; level_ = level; rising_ = rising; position_ = position;
    base_ = Cells * (position > 1000 ? 1000 : position) / 1000;
    if (base_ < 2 * MaxTicks) base_ = 2 * MaxTicks;
    if (base_ > Cells - 2 * MaxTicks) base_ = Cells - 2 * MaxTicks;
    clear();
}
void Ets::arm() {
    if (!ticks_) { phase_ = Invalid; return; }
    CRM_APB1EN |= 1U;                              /* TMR2's clock: nobody else turns it on */
    tmr2->ctrl1 = 0;
    tmr2->iden = 0;
    tmr2->div = 0;
    tmr2->pr = ticks_ - 1;
    tmr2->cm1 = 0x01;                              /* CH1 captures TI1 (PA0), no filter */
    // The comparator is high while the signal is below the level: its falling edge is the
    // signal's rising one.
    tmr2->cctrl = rising_ ? 0x3 : 0x1;
    tmr2->stctrl = (2U << 4) | 4U;                 /* reset by ITR2 = TMR3's update */
    tmr2->swevt = 1;
    (void)tmr2->c1dt;                              /* clear a stale capture */
    tmr2->ists = 0;
    tmr2->ctrl1 = 1;
    phase_ = Invalid;
}
void Ets::stamp() {
    if (!ticks_) return;
    const uint32_t flags = tmr2->ists, value = tmr2->c1dt;
    if (tmr2->pr != ticks_ - 1 || !(flags & 2) || (flags & (1U << 9)) || value >= ticks_) {
        phase_ = Invalid;
        return;
    }
    phase_ = value;
}
bool Ets::fold(const FrameView &frame) {
    const uint32_t ticks = ticks_, phase = phase_;
    phase_ = Invalid;
    if (!ticks) return false;
    const auto &meta = frame.metadata();
    if (phase >= ticks || !meta.triggered || !meta.ring || !frame.valid()) return false;
    const uint8_t *bytes = frame.bytes();
    const int32_t trigger = int32_t(meta.triggerIndex);
    const auto point = [&](int32_t i) {
        uint32_t position = meta.origin + uint32_t(i);
        if (position >= meta.ring) position -= meta.ring;
        return int(int8_t(bytes[position]));
    };
    // The phase is the gate's edge's, the record's trigger the edge nearest the DMA cursor read 1.3 us
    // later: the same edge only while no other lies that near. One edge within Alone points either side,
    // counted with a few codes of hysteresis, or the record is not folded.
    {
        int32_t from = trigger - Alone, to = trigger + Alone, edges = 0;
        if (from < 0) from = 0;
        if (to > int32_t(meta.samples)) to = int32_t(meta.samples);
        bool before = rising_ ? point(from) < level_ - Hysteresis : point(from) > level_ + Hysteresis;
        for (int32_t i = from + 1; i < to; ++i) {
            const int value = point(i);
            if (before && (rising_ ? value >= level_ + Hysteresis : value <= level_ - Hysteresis)) { ++edges; before = false; }
            else if (!before && (rising_ ? value < level_ - Hysteresis : value > level_ + Hysteresis)) before = true;
        }
        if (edges != 1) return false;
    }
    // The comparator's edge reaches TMR2 Skew ticks after the ADC samples the same instant of the
    // signal (measured on the generator's edge at 34.3 MS/s: with no correction the cells of the
    // phases 1 and 0 lay one sample late). A delay in time, so the same count at every rate.
    const uint32_t turned = (phase + ticks - Skew % ticks) % ticks;
    const int32_t offset = int32_t(ticks - 1 - turned) + int32_t(base_);
    int32_t first = trigger - int32_t(base_ / ticks) - 1, last = trigger + int32_t((Cells - base_) / ticks) + 1;
    if (first < 0) first = 0;
    if (last > int32_t(meta.samples)) last = int32_t(meta.samples);
    for (int32_t i = first; i < last; ++i) {
        const int32_t cell = (i - trigger) * int32_t(ticks) + offset;
        if (cell < 0 || cell >= int32_t(Cells)) continue;
        if (!(seen_[cell >> 3] & (1U << (cell & 7)))) { seen_[cell >> 3] |= uint8_t(1U << (cell & 7)); ++filled_; }
        bins_[cell] = int8_t(point(i));
    }
    folded_[turned] = ++records_;
    if (filled_ + 2 * ticks < Cells) return false; // The ends can lack a cell or two for good.
    for (uint32_t t = 0; t < ticks; ++t)
        if (!folded_[t] || records_ - folded_[t] > FreshRecords) return false;
    return true;
}
uint32_t Ets::render(uint8_t *points) {
    int8_t last = bins_[0];
    for (uint32_t cell = 0; cell < Cells && !(seen_[cell >> 3] & (1U << (cell & 7))); ++cell) last = bins_[cell + 1 < Cells ? cell + 1 : cell];
    for (uint32_t cell = 0; cell < Cells; ++cell) {
        if (seen_[cell >> 3] & (1U << (cell & 7))) last = bins_[cell];
        points[cell] = uint8_t(last);
    }
    // The first cell at or past the level, about where the edge was folded to: the record's trigger.
    const uint32_t from = base_ - ticks_, to = base_ + ticks_;
    for (uint32_t cell = from; cell < to; ++cell) {
        const int before = int8_t(points[cell - 1]), at = int8_t(points[cell]);
        if (rising_ ? before < level_ && at >= level_ : before > level_ && at <= level_) return cell;
    }
    return base_ - 1;
}
} // namespace openosc::scope
