// Equivalent-time sampling's composite record (ets.hpp).
#include "openosc/acquisition/ets.hpp"
#include "openosc/acquisition/frame.hpp"
#include "at32.hpp"
#include <cstring>

namespace openosc::scope {
namespace {
using namespace at32;
constexpr uint32_t Invalid = ~0U;
// A phase older than this many folded records is stale: seven come in within a few dozen records of a
// signal that is not locked to the sample clock.
constexpr uint32_t FreshRecords = 128;
constexpr uint32_t Wide = 1U << 28; // Sample periods in TMR2's round where it counts 32 bits.
// Timer ticks from a sample's lane request, as the reference counts them, to the count stamp() gives an edge
// that the ADC sampled at the same instant; negative: the ADC's pipeline. One number for every record, so it
// only moves the fold as a whole. Measured: with it the edge of an ESP32-H2's pin, a cell or two, lies on the
// trigger's cell.
constexpr int64_t Lead = -29;
// The gate's handler reads the DMA's count about 1.3 us after the edge; the edge TMR2 holds is that one or a
// later one. Samples, from the handler's count back.
constexpr int64_t EventLag = 48, EventNear = 2048;
uint32_t ticks_ = 0, base_ = Ets::Cells / 2, position_ = 500;
int16_t level_ = 0;
bool rising_ = true;
uint32_t modulus_ = 0;                 // TMR2's round in ticks.
uint32_t reference_ = 0;               // TMR2's count at the counted lane's request of the group ...
uint64_t written_ = 0;                 // ... that completed this many samples.
bool referred_ = false;
volatile uint32_t captured_ = Invalid; // TMR2's count at the trigger's edge.
// The gate takes the first edge after the arming, and so must the fold: a later one (ringing across the level,
// the next period of a fast signal) writes over TMR2's capture register before the gate's handler reads it.
// TMR2's trigger output pulses with every capture, and TMR9, armed with the gate and started by the first pulse,
// counts the same clock on from that edge: TMR2's count less TMR9's is the edge's, whenever they are read.
// (A DMA transfer of the first capture was tried instead: most folds then had a wrong sample next to the edge.
// The transfer holds DMA1 at the trigger's instant, where two of the ADC's lanes are served.) TMR9 is this
// module's alone.
Timer *const tmr9 = reinterpret_cast<Timer *>(0x40014C00);
bool running_ = false;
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
    captured_ = Invalid;
}
void Ets::configure(uint32_t ticks, int16_t level, bool rising, uint32_t position) {
    if (ticks > MaxTicks) ticks = 0;
    if (ticks == ticks_ && level == level_ && rising == rising_ && position == position_) return;
    ticks_ = ticks; level_ = level; rising_ = rising; position_ = position;
    if (!ticks && running_) { // Folding is over: TMR2 and its channel rest.
        tmr2->ctrl1 = 0; tmr2->cctrl = 0;
        tmr9->ctrl1 = 0; tmr9->stctrl = 0;
        running_ = false;
    }
    base_ = Cells * (position > 1000 ? 1000 : position) / 1000;
    if (base_ < 2 * MaxTicks) base_ = 2 * MaxTicks;
    if (base_ > Cells - 2 * MaxTicks) base_ = Cells - 2 * MaxTicks;
    clear();
}
bool Ets::active() { return ticks_ != 0; }
void Ets::run() {
    referred_ = false; captured_ = Invalid;
    if (!ticks_) return;
    CRM_APB1EN |= 1U;                              /* TMR2's clock: nobody else turns it on */
    tmr2->ctrl1 = 0;
    tmr2->iden = 0;
    tmr2->stctrl = 0;
    tmr2->div = 0;
    tmr2->ctrl1 = 1U << 10;                        /* 32 bits */
    tmr2->pr = ticks_ * Wide - 1;
    if (tmr2->pr != ticks_ * Wide - 1) tmr2->pr = ticks_ * (65536 / ticks_) - 1;
    modulus_ = tmr2->pr + 1;
    tmr2->cm1 = 0x01;                              /* CH1 captures TI1 (PA0), no filter */
    tmr2->cctrl = 0;
    tmr2->swevt = 1;
    tmr2->ists = 0;
    tmr2->stctrl = (2U << 4) | 6U;                 /* started by ITR2 = TMR3's period, and counts on */
    tmr2->ctrl2 = 3U << 4;                         /* trigger output: a pulse with every capture of CH1 */
    CRM_APB2EN |= 1U << 19;                        /* TMR9 */
    tmr9->ctrl1 = 0;
    tmr9->stctrl = 0;
    running_ = true;
}
void Ets::reference(uint32_t timer, uint32_t since, uint64_t written) {
    referred_ = ticks_ && modulus_ && timer < modulus_ && since < Lanes * ticks_ && written >= Lanes;
    if (!referred_) return;
    reference_ = timer >= since ? timer - since : timer + modulus_ - since;
    written_ = written;
}
void Ets::arm() {
    captured_ = Invalid;
    if (!ticks_) return;
    tmr9->ctrl1 = 0;
    tmr9->stctrl = 0;
    // The comparator is high while the signal is below the level: its falling edge is the
    // signal's rising one. Switching the capture on can make a capture by itself: TMR9 is armed after it.
    tmr2->cctrl = rising_ ? 0x3 : 0x1;
    tmr9->iden = 0;
    tmr9->div = 0;
    tmr9->pr = 0xFFFF;
    tmr9->swevt = 1;
    tmr9->ists = 0;
    tmr9->stctrl = 6U;                             /* started by ITR0 = TMR2's trigger output */
}
void Ets::stamp() {
    if (!ticks_ || !referred_) return;
    uint32_t since, now;                           /* two loads one after the other: a fixed distance */
    __asm volatile("ldr %0, [%2, #0x24]\n ldr %1, [%3, #0x24]" : "=&r"(since), "=&r"(now) : "r"(tmr9), "r"(tmr2));
    // Not started: no edge was captured. Gone round (273 us): the handler came too late to tell.
    if (!(tmr9->ctrl1 & 1U) || (tmr9->ists & 1U) || now >= modulus_) { captured_ = Invalid; return; }
    since &= 0xFFFF;
    captured_ = now >= since ? now - since : now + modulus_ - since;
}
bool Ets::fold(const FrameView &frame, uint64_t event) {
    const uint32_t ticks = ticks_, captured = captured_;
    captured_ = Invalid;
    if (!ticks || captured == Invalid || !referred_) return false;
    const auto &meta = frame.metadata();
    if (!meta.triggered || !meta.ring || !frame.valid()) return false;
    const uint8_t *bytes = frame.bytes();
    const auto point = [&](int32_t i) {
        uint32_t position = meta.origin + uint32_t(i);
        if (position >= meta.ring) position -= meta.ring;
        return int(int8_t(bytes[position]));
    };
    // The edge in timer ticks from the reference, less the lead: whole sample periods of it are the sample's
    // number, the rest its phase.
    const int64_t elapsed = int64_t(captured >= reference_ ? captured - reference_ : captured + modulus_ - reference_) - Lead;
    int64_t periods = elapsed / int64_t(ticks), phase = elapsed % int64_t(ticks);
    if (phase < 0) { phase += ticks; --periods; }
    // TMR2 may have gone round while the gate waited: the round that brings the sample nearest the handler's count.
    const int64_t round = int64_t(modulus_ / ticks), rough = int64_t(event) - EventLag;
    int64_t sample = int64_t(written_) - int64_t(Lanes) + periods;
    if (rough > sample) sample += (rough - sample + round / 2) / round * round;
    if (sample < 0 || sample > int64_t(event) + 16 || int64_t(event) - sample > EventNear) return false;
    // The record's index of that sample: the last one taken before the edge.
    const uint32_t at = uint32_t(uint64_t(sample) % meta.ring);
    const uint32_t before = at >= meta.origin % meta.ring ? at - meta.origin % meta.ring : at + meta.ring - meta.origin % meta.ring;
    if (before >= meta.samples) return false;
    const int32_t edge = int32_t(before), offset = int32_t(base_) - 1 - int32_t(phase);
    int32_t first = edge - int32_t(base_ / ticks) - 1, last = edge + int32_t((Cells - base_) / ticks) + 2;
    if (first < 0) first = 0;
    if (last > int32_t(meta.samples)) last = int32_t(meta.samples);
    for (int32_t i = first; i < last; ++i) {
        const int32_t cell = (i - edge) * int32_t(ticks) + offset;
        if (cell < 0 || cell >= int32_t(Cells)) continue;
        if (!(seen_[cell >> 3] & (1U << (cell & 7)))) { seen_[cell >> 3] |= uint8_t(1U << (cell & 7)); ++filled_; }
        bins_[cell] = int8_t(point(i));
    }
    folded_[phase] = ++records_;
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
