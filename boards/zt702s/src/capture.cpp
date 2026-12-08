#include "openosc/acquisition/capture.hpp"
#include "openosc/acquisition/capture_faults.hpp"
#include "openosc/acquisition/ets.hpp"
#include "openosc/acquisition/sample_plan.hpp"
#include "openosc/acquisition/trigger_record.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/platform/critical_section.hpp"
#include "openosc/platform/interrupts.hpp"
#include "openosc/platform/scratch.hpp"
#include "openosc/settings/json_workspace.hpp"
#include "at32.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

extern "C" {
__attribute__((used)) OpenoscCaptureFaults openosc_capture_faults{};
void DMA1_Channel2_IRQHandler(void) { openosc::scope::CaptureDma::interrupt(); }
}
namespace openosc::scope {
void captureFault(uint32_t value) {
    CriticalSection guard;
    openosc_capture_faults.last = value;
    openosc_capture_faults.count = openosc_capture_faults.count + 1;
}
CaptureDma *CaptureDma::active_ = nullptr;
namespace {
using namespace at32;
constexpr uint32_t Channel2Request = 1U << 10; // TMR3 IDEN: a DMA request on channel 2's compare.
constexpr uint32_t LaneRequests = 0x1E00;      // TMR5 IDEN: all four channels' compares.
constexpr uint32_t DmaOff = 0x2080, DmaRing = 1U << 5, DmaInterrupts = (1U << 1) | (1U << 3);
void clockAdc(const CaptureTiming &timing) {
    const bool coldFast = !(tmr3->ctrl1 & 1U) && timing.fourLanes();
    tmr3->ctrl1 = 0;
    tmr3->iden = 0;
    if (coldFast) {
        // Warm up the MS9280 at 8 MHz (50 % duty) before stepping to >24 MS/s so a cold start
        // never leaves the ADC pipeline latched at a constant code.
        tmr3->div = 0;
        tmr3->pr = 29;
        tmr3->c2dt = tmr3->c3dt = 15;
        tmr3->cval = 0;
        tmr3->swevt = 1;
        tmr3->ists = 0;
        tmr3->ctrl1 = 1;
        for (volatile uint32_t i = 0; i < 2400; ++i) __asm volatile("nop");
        tmr3->ctrl1 = 0;
    }
    tmr3->div = timing.prescaler;
    tmr3->pr = timing.period - 1U;
    tmr3->c2dt = tmr3->c3dt = (timing.period + 1U) / 2U;
    tmr3->cval = 0;
    tmr3->swevt = 1;
    tmr3->ists = 0;
    tmr3->ctrl1 = 1;
}
// Offset binary to two's complement, the whole ring.
void toSigned(const CaptureBuffer &buffer) {
    auto *word = reinterpret_cast<uint32_t *>(buffer.lanes[0]);
    for (auto *const end = word + buffer.laneTransfers / 4; word < end; word += 4) { // The ring is a multiple of 16 bytes.
        const uint32_t a = word[0], b = word[1], c = word[2], d = word[3];
        word[0] = a ^ 0x80808080U; word[1] = b ^ 0x80808080U; word[2] = c ^ 0x80808080U; word[3] = d ^ 0x80808080U;
    }
}
// Offset binary codes less `offset`, the ADC's own end at 255 kept: it shows a clipped signal.
inline uint32_t shifted(uint32_t codes, uint32_t offset) {
    uint32_t out, top;
    __asm("uqsub8 %0, %2, %3\n uadd8 %1, %2, %4\n sel %0, %2, %0"
          : "=&r"(out), "=&r"(top) : "r"(codes), "r"(offset), "r"(0x01010101U) : "cc");
    return out;
}
void stopLanes() {
    tmr5->iden = 0;
    tmr5->stctrl = 0;
    tmr5->ctrl1 = 0;
}
} // namespace

void CaptureDma::startLanes(const CaptureTiming &timing, uint32_t mode) {
    CRM_APB1EN |= 1U << 3; // TMR5.
    CRM_AHBEN |= 1U << 1;  // DMA2.
    dmaRequests(0, 0x58, 0x5A);
    dmaRequests(1, 0x59, 0x5B);
    stopLanes();
    tmr5->div = 0;
    tmr5->pr = 4U * timing.period - 1U;
    tmr5->cm1 = tmr5->cm2 = 0;
    tmr5->cctrl = 0;
    tmr5->c1dt = timing.period - 1U;
    tmr5->c2dt = 2U * timing.period - 1U;
    tmr5->c3dt = 3U * timing.period - 1U;
    tmr5->c4dt = 4U * timing.period - 1U;
    tmr5->swevt = 1;
    tmr5->cval = 0;
    tmr5->ists = 0;
    laneOffset_ = timing.period == 9 ? 0x01010101U : 0x02020202U; // Measured: +2 codes at 34.3 and 30 MS/s against 24.
    const uint32_t quarter = buffer_.laneTransfers / 4;
    for (unsigned i = 0; i < 4; ++i) {
        scopeLanes[i]->ctrl = DmaOff;
        scopeLanes[i]->dtcnt = quarter;
        scopeLanes[i]->paddr = GPIOB + 0x08;
        scopeLanes[i]->maddr = uint32_t(reinterpret_cast<uintptr_t>(buffer_.bytes() + i * quarter));
    }
    dmaClear = dma2Clear = 0xFF;
    for (unsigned i = 0; i < 4; ++i) scopeLanes[i]->ctrl = DmaOff | (mode & DmaRing) | (i == CountedLane ? mode & DmaInterrupts : 0U) | 1U;
    tmr5->iden = LaneRequests;
    tmr5->stctrl = 0x16; // Started by TMR3's next period.
}
void CaptureDma::orderLanes() {
    const uint32_t quarter = buffer_.laneTransfers / 4;
    Scratch::enter(Scratch::Owner::Capture);
    std::memcpy(Scratch::memory(), buffer_.bytes() + quarter, 3 * quarter);
    const auto *a = reinterpret_cast<const uint32_t *>(buffer_.bytes()), *b = reinterpret_cast<const uint32_t *>(Scratch::memory());
    const uint32_t words = quarter / 4, offset = laneOffset_;
    auto *out = reinterpret_cast<uint32_t *>(buffer_.bytes()) + buffer_.laneTransfers / 4;
    for (uint32_t i = words; i-- > 0;) { // From the end: what is written lies behind what is still to be read.
        constexpr uint32_t Even = 0x00FF00FF, Sign = 0x80808080;
        const uint32_t w0 = a[i], w1 = b[i], w2 = b[i + words], w3 = b[i + 2 * words];
        const uint32_t p = (w0 & Even) | (w1 & Even) << 8, q = (w2 & Even) | (w3 & Even) << 8;
        const uint32_t r = (w0 >> 8 & Even) | (w1 & ~Even), s = (w2 >> 8 & Even) | (w3 & ~Even);
        out -= 4;
        out[0] = shifted((p & 0xFFFF) | q << 16, offset) ^ Sign;
        out[1] = shifted((r & 0xFFFF) | s << 16, offset) ^ Sign;
        out[2] = shifted(p >> 16 | (q & 0xFFFF0000), offset) ^ Sign;
        out[3] = shifted(r >> 16 | (s & 0xFFFF0000), offset) ^ Sign;
    }
}
void CaptureDma::makeSigned() { if (fourLanes_) orderLanes(); else toSigned(buffer_); }

bool CaptureTiming::calculate(uint32_t clock, Rational requested, CaptureTiming &output) {
    if (!clock || !requested.valid() || requested.value() > double(clock) / MinimumTicks) return false;
    // Ten millionths over a whole number of ticks is that number: the highest rate is none of whole Hz.
    const uint64_t ticks = (uint64_t(clock) * requested.denominator + requested.numerator - 1 - requested.numerator / 100000) / requested.numerator;
    const uint64_t divider = (ticks + 65534) / 65535;
    if (ticks < MinimumTicks || divider > 65536) return false;
    const uint64_t period = (ticks + divider - 1) / divider;
    CaptureTiming candidate;
    candidate.prescaler = uint16_t(divider - 1);
    candidate.period = uint16_t(period);
    const uint64_t total = divider * period;
    if (total > UINT32_MAX) return false;
    const uint32_t common = std::gcd(clock, uint32_t(total));
    candidate.sampleRate = {clock / common, uint32_t(total) / common};
    output = candidate;
    return true;
}
bool CaptureTiming::points(uint32_t clock, Rational rate, uint32_t pointsPerTransfer, CaptureTiming &output, Rational &actual) {
    if (pointsPerTransfer != 1 || !calculate(clock, rate, output)) return false;
    actual = output.sampleRate;
    return true;
}
void CaptureDma::quiesce(bool stopClock) {
    gate_.stop();
    tmr3->iden = 0;
    if (fourLanes_) stopLanes();
    disable(IrqDmaChannel2);
    if (fourLanes_) for (auto *lane : scopeLanes) lane->ctrl = DmaOff;
    scopeDma->ctrl = DmaOff;
    dmaClear = DmaAll;
    gate_.releaseLines();
    if (stopClock) tmr3->ctrl1 = 0;
}
void CaptureDma::abandon(DataStatus status) {
    quiesce(false);
    mailbox_.cancel();
    status_ = status;
}
bool CaptureDma::start(FrameMetadata metadata, const FrontendSettings &settings, const CaptureBuffer &buffer, bool rolling,
                       int16_t triggerLevel, const TriggerSettings *trigger) {
    const uint32_t began = Board::milliseconds();
    const bool gated = trigger && !rolling;
    if (mailbox_.state() != FrameMailbox::State::Idle || !buffer.valid() || metadata.layout != buffer.layout() || !metadata.valid() ||
        metadata.samples != metadata.ring || metadata.samples % 4 || metadata.origin || metadata.samples > buffer.capacityPoints() ||
        (!gated && metadata.samples != buffer.ringPoints()) || (rolling && !metadata.rolling) || (trigger && !trigger->valid()) ||
        settings.interleave) {
        status_ = DataStatus::InvalidArgument;
        return false;
    }
    CaptureTiming timing;
    Rational rate;
    if (!CaptureTiming::points(TimerClock::apb1(), metadata.samplesPerSecond, 1, timing, rate)) {
        status_ = DataStatus::Unsupported;
        return false;
    }
    if (timing.fourLanes() && (rolling || buffer.laneTransfers % 16 || 3 * buffer.laneTransfers / 4 > Scratch::Bytes)) {
        status_ = DataStatus::Unsupported;
        return false;
    }
    const bool fresh = !lease_.valid();
    if (fresh && !resources_.acquire(PeripheralResources::ScopeDma, lease_)) { status_ = DataStatus::Busy; return false; }
    if (!frontend_.scope(settings, triggerLevel)) {
        if (fresh) lease_.release();
        status_ = DataStatus::Uncalibrated;
        return false;
    }
    quiesce(false);
    clockAdc(timing);
    metadata.samplesPerSecond = rate;
    if (rolling) metadata.timestampUs += uint64_t(Board::milliseconds() - began) * 1000 + uint64_t(500000.0 / rate.value());
    // A retry keeps the original Auto wait. A new capture or changed settings start a new one.
    if (!gated || trigger->mode != TriggerMode::Auto) autoWaiting_ = false;
    else if (!autoWaiting_ || *trigger != trigger_ || metadata.samples != requestedSamples_ ||
             rate.numerator != metadata_.samplesPerSecond.numerator || rate.denominator != metadata_.samplesPerSecond.denominator) {
        autoWaiting_ = true;
        autoSince_ = began;
    }
    rolling_ = rolling; gated_ = gated; frozen_ = false; forced_ = false;
    requestedSamples_ = metadata.samples;
    if (gated_) { metadata.ring = buffer.ringPoints(); trigger_ = *trigger; }
    // Equivalent time, where the request may (FrontendSettings::equivalentTime) and the four lanes run: the fastest rates.
    Ets::configure(gated_ && settings.equivalentTime && timing.fourLanes() ? timing.period : 0, triggerLevel,
                   gated_ && trigger_.comparatorEdge() == Edge::Rising, gated_ ? trigger_.position : 0);
    metadata_ = metadata;
    buffer_ = buffer;
    cycles_ = 0;
    active_ = this;
    const auto refused = [&](DataStatus status) {
        if (fresh) lease_.release();
        active_ = nullptr; status_ = status;
        return false;
    };
    if (!mailbox_.begin()) return refused(DataStatus::Busy);
    slack_ = gated_ && !trigger_.videoSearchMs()
        ? TriggerRecord::slack(requestedSamples_, buffer.capacityPoints(), SamplePlan::headroom(buffer, rate.numerator / rate.denominator)) : 0;
    if (gated_ && !gate_.prepare(trigger_, rate, requestedSamples_, frontend_.unsettledMs(Board::milliseconds()), slack_)) {
        captureFault(1U << 18);
        mailbox_.cancel();
        return refused(DataStatus::HardwareError);
    }
    fourLanes_ = timing.fourLanes();
    if (!fourLanes_) {
        dmaRequests(0, 0, 0x49);
        scopeDma->dtcnt = buffer.laneTransfers;
        scopeDma->paddr = GPIOB + 0x08;
        scopeDma->maddr = uint32_t(reinterpret_cast<uintptr_t>(buffer.lanes[0]));
    }
    status_ = DataStatus::Ok;
    deadline_ = Board::milliseconds() + uint32_t(1000.0 * metadata.samples / rate.value()) + 1000;
    launch(timing);
    return true;
}
// The interrupts are off from the first request to the armed gate. Its own function, kept out of start() and in
// the zero-wait flash (link.ld): inlined into the caller in the slow flash it held them off for 16 to 45 us at
// every capture's start (measured), and an edge in that time got its handlers that late.
__attribute__((noinline)) void CaptureDma::launch(const CaptureTiming &timing) {
    CriticalSection guard;
    enable(IrqDmaChannel2, 1); // With the trigger's: neither interrupts the other.
    const uint32_t mode = DmaInterrupts | (rolling_ || gated_ ? DmaRing : 0U);
    tmr3->ists = 0;
    if (fourLanes_) { startLanes(timing, mode); Ets::run(); }
    else {
        scopeDma->ctrl = DmaOff | mode | 1U;
        tmr3->iden = Channel2Request;
    }
    if (gated_) gate_.begin(*this);
}
void CaptureDma::interrupt() {
    CriticalSection guard;
    const uint32_t flags = dmaStatus;
    dmaClear = flags & DmaAll;
    auto *self = active_;
    if (!self) { disable(IrqDmaChannel2); return; }
    if (flags & DmaError) { captureFault(flags & DmaAll); self->abandon(DataStatus::HardwareError); return; }
    if (!(flags & DmaFull) || self->frozen_) return;
    self->cycles_ = self->cycles_ + 1;
    if (self->rolling_) { self->completed_ = self->completed_ + 1; return; }
    if (self->gated_) return;
    self->quiesce(false);
    self->frozen_ = true; // A finite record: service() publishes it.
}
uint64_t CaptureDma::written() const {
    uint32_t flags = dmaStatus, left = scopeDma->dtcnt & 0xFFFF;
    const uint32_t after = dmaStatus;
    if ((flags ^ after) & DmaFull) { flags = after; left = scopeDma->dtcnt & 0xFFFF; }
    return written(flags, left);
}
uint64_t CaptureDma::written(uint32_t flags, uint32_t left) const {
    const uint32_t lanes = fourLanes_ ? 4 : 1, ring = buffer_.laneTransfers / lanes;
    if (flags & DmaFull && !left) left = ring;
    return ((cycles_ + (flags & DmaFull ? 1 : 0)) * ring + (ring - left)) * lanes;
}
// TMR2's count against the samples written, for the fold: the counted lane's count, with TMR5 (whose third
// compare asks for that lane's transfers) and TMR2 read between two readings of it that agree. The timers are
// on the slower peripheral bus, a pass takes 17 ticks of the round's 28 (measured: the count moved within it
// when TMR5 was read 20 to 36 ticks after the compare, so it moves within 8 ticks of the compare), so two in
// five passes have the count still and are 9 to 19 ticks after the compare: the transfer of that compare is in
// the count. TMR5 and TMR2 by two loads one after the other: their distance does not depend on the code around.
// The interrupts are masked.
__attribute__((noinline)) void CaptureDma::refer() {
    const uint32_t round = tmr5->pr + 1, compare = tmr5->c3dt; // CountedLane's.
    static_assert(CountedLane == 2);
    for (unsigned tries = 0; tries < 48; ++tries) {
        uint32_t lanes, timer;
        const uint32_t before = scopeDma->dtcnt;
        __asm volatile("ldr %0, [%2, #0x24]\n ldr %1, [%3, #0x24]" : "=&r"(lanes), "=&r"(timer) : "r"(tmr5), "r"(tmr2));
        const uint32_t flags = dmaStatus, left = scopeDma->dtcnt;
        uint32_t since = lanes + round - compare;
        if (since >= round) since -= round;
        if (before == left && since >= 8 && since <= 20) { Ets::reference(timer, since, written(flags, left & 0xFFFF)); return; }
        if (tries & 1) __asm volatile("nop"); // No pass length keeps in step with the round for good.
    }
    Ets::reference(~0U, ~0U, 0);
}
void CaptureDma::triggerArmed() {
    CriticalSection guard;
    if (fourLanes_ && Ets::active()) refer();
    if (trigger_.mode == TriggerMode::Auto || trigger_.qualified()) return;
    armCursor_ = written();
}
void CaptureDma::triggerEvent(bool external) {
    CriticalSection guard;
    eventCursor_ = written();
    comparatorEvent_ = external;
}
void CaptureDma::freezeRecord() {
    CriticalSection guard;
    tmr3->iden = 0;
    if (fourLanes_) stopLanes();
    for (volatile unsigned settle = 0; settle < 16; settle = settle + 1) {} // A request already raised is served.
    uint64_t end = written();
    uint64_t ring = buffer_.laneTransfers;
    if (fourLanes_) { // The lanes stop within one group of each other; further apart, one missed requests.
        const int32_t quarter = int32_t(buffer_.laneTransfers / 4);
        int32_t least = 0, most = 0;
        for (auto *lane : scopeLanes) {
            int32_t ahead = int32_t(scopeDma->dtcnt & 0xFFFF) - int32_t(lane->dtcnt & 0xFFFF);
            if (ahead > quarter / 2) ahead -= quarter;
            if (ahead < -quarter / 2) ahead += quarter;
            least = std::min(least, ahead); most = std::max(most, ahead);
        }
        if (most - least > 1) { captureFault(1U << 23 | uint32_t(most - least)); end = ring = 0; }
        else { end -= uint32_t(-least) * 4U; ring -= 4; }
    }
    stopped_ = {end > ring ? end - ring : 0, end};
    quiesce(false);
    frozen_ = true;
}
uint32_t CaptureDma::autoWaitMs(uint32_t samples, Rational rate) {
    if (!rate.valid()) return 1000;
    const uint64_t ms = uint64_t(samples) * 1000 * rate.denominator / rate.numerator;
    return uint32_t(std::clamp<uint64_t>(ms, 20, 1000));
}
bool CaptureDma::force() {
    if (!gated_ || mailbox_.state() != FrameMailbox::State::Capturing) return false;
    const bool timedVideo = trigger_.videoSearchMs() != 0;
    if (frozen_) {
        if (timedVideo) forced_ = true; // The timer's event is a candidate, which could still be rejected.
        return true;
    }
    const bool before = forced_;
    forced_ = true; // First: in Armed the event runs inside force().
    const auto result = gate_.force();
    if (result == TriggerGate::Force::Refused || (result == TriggerGate::Force::Triggered && !timedVideo)) forced_ = before;
    return result != TriggerGate::Force::Refused;
}
void CaptureDma::publishFinite() {
    frozen_ = false;
    if (fourLanes_ && !JsonWorkspace::idle()) { mailbox_.cancel(); status_ = DataStatus::NoData; return; } // It holds the Scratch.
    makeSigned();
    const uint16_t *banks[4] = {buffer_.lanes[0], nullptr, nullptr, nullptr};
    if (mailbox_.publish(FrameView(metadata_, banks, buffer_.wordsPerLane()))) { completed_ = completed_ + 1; status_ = DataStatus::Ok; }
    else { mailbox_.cancel(); status_ = DataStatus::InvalidArgument; }
}
void CaptureDma::publishTriggered() {
    frozen_ = false; edgeless_ = false;
    if (stopped_.size() < 4 || stopped_.size() > buffer_.ringPoints()) {
        captureFault(1U << 22 | uint32_t(std::min<uint64_t>(stopped_.size(), 0x3fffff)));
        mailbox_.cancel(); status_ = DataStatus::Overflow;
        return;
    }
    if (fourLanes_ && !JsonWorkspace::idle()) { mailbox_.cancel(); status_ = DataStatus::NoData; return; } // It holds the Scratch.
    makeSigned();
    uint64_t first = stopped_.first;
    const uint64_t end = stopped_.end, event = eventCursor_;
    const uint32_t pre = uint32_t(uint64_t(requestedSamples_ - 1) * trigger_.position / 1000);
    if (const uint32_t ms = trigger_.videoSearchMs()) {
        const uint32_t history = pre + SamplePlan::durationPoints(metadata_.samplesPerSecond, ms);
        if (event > history) first = std::max(first, event - history);
    }
    auto metadata = metadata_;
    metadata.samples = uint32_t(end - first); metadata.origin = uint32_t(first % metadata.ring);
    metadata.clearTrigger(); metadata.forced = forced_;
    const double offset = double(first) * 1000000 / metadata.samplesPerSecond.value();
    if (!std::isfinite(offset) || offset >= double(UINT64_MAX - metadata.timestampUs)) {
        mailbox_.cancel(); status_ = DataStatus::InvalidArgument;
        return;
    }
    metadata.timestampUs += uint64_t(offset);
    const uint16_t *banks[4] = {buffer_.lanes[0], nullptr, nullptr, nullptr};
    const FrameView ring(metadata, banks, buffer_.wordsPerLane());
    const uint32_t target = event <= first ? 0 : uint32_t(std::min<uint64_t>(metadata.samples - 1, event - first));
    const uint32_t arm = armCursor_ <= first ? 0 : uint32_t(std::min<uint64_t>(metadata.samples, armCursor_ - first));
    const uint32_t wait = std::max<uint32_t>(autoWaitMs(requestedSamples_, metadata.samplesPerSecond), trigger_.type == TriggerType::Video ? 120 : 0);
    const bool waited = !autoWaiting_ || Board::milliseconds() - autoSince_ >= wait;
    auto frame = TriggerRecord::select(ring, trigger_, requestedSamples_, target, forced_, comparatorEvent_, waited, arm);
    if (!frame.valid()) {
        if (trigger_.qualified()) ++misses_;
        mailbox_.cancel(); status_ = DataStatus::NoData; // A comparator event must agree with the raw edge.
        return;
    }
    if (comparatorEvent_ && frame.metadata().triggered && !frame.metadata().forced) {
        const uint32_t size = ring.metadata().ring ? ring.metadata().ring : 1;
        const uint32_t start = uint32_t((uint64_t(frame.metadata().origin) + size - ring.metadata().origin % size) % size);
        frame = frame.withEvent(int32_t(int64_t(target) - start - frame.metadata().triggerIndex));
    }
    metadata_ = frame.metadata();
    if (comparatorEvent_ && frame.metadata().triggered && !frame.metadata().forced && Ets::fold(frame, eventCursor_)) {
        // The fold is whole: it takes this record's place, in this record's memory (its points are in the fold).
        auto folded = frame.metadata();
        folded.samples = folded.ring = Ets::Cells; folded.origin = 0;
        folded.samplesPerSecond = {TimerClock::apb1(), 1};
        folded.equivalentTime = true;
        folded.triggerShift = 0; folded.eventOffset = 0; folded.eventKnown = false;
        const uint32_t at = Ets::render(buffer_.bytes());
        const uint16_t *lanes[4] = {buffer_.lanes[0], nullptr, nullptr, nullptr};
        frame = FrameView(folded, lanes, buffer_.wordsPerLane()).withTrigger(true, at, frame.metadata().triggerEdge).withPretrigger(at);
    }
    edgeless_ = !frame.metadata().triggered;
    edgelessSequence_ = frame.metadata().sequence; edgelessTimestamp_ = frame.metadata().timestampUs;
    if (mailbox_.publish(frame)) { completed_ = completed_ + 1; status_ = DataStatus::Ok; autoWaiting_ = false; }
    else { mailbox_.cancel(); status_ = DataStatus::InvalidArgument; }
}
CaptureProgress CaptureDma::progress() const {
    CriticalSection guard;
    CaptureProgress result;
    result.sequence = metadata_.sequence; result.status = status_;
    result.active = lease_.valid() && (rolling_ || gated_) && !frozen_ && mailbox_.state() == FrameMailbox::State::Capturing;
    if (result.active) result.words = written();
    return result;
}
uint64_t CaptureDma::rollingAvailable() const {
    if (!rolling_ || mailbox_.state() != FrameMailbox::State::Capturing) return 0;
    CriticalSection guard;
    const uint64_t points = written();
    return points ? points - 1 : 0;
}
bool CaptureDma::stop(bool stopClock) {
    if (!lease_.valid()) {
        if (stopClock) tmr3->ctrl1 = 0;
        autoWaiting_ = false;
        return true;
    }
    quiesce(stopClock);
    mailbox_.cancel();
    if (mailbox_.state() == FrameMailbox::State::Ready) {
        FrameLease pending;
        if (mailbox_.acquire(pending)) pending.release();
    }
    active_ = nullptr;
    rolling_ = gated_ = false; frozen_ = false; autoWaiting_ = false;
    lease_.release();
    return true;
}
bool CaptureDma::pauseTriggerWait() {
    {
        CriticalSection guard;
        if (!awaitingTrigger()) return false;
        gate_.stop();
    }
    const bool waiting = autoWaiting_;
    if (!stop(false)) return false;
    autoWaiting_ = waiting;
    return true;
}
void CaptureDma::service(uint32_t now) {
    if (frozen_) { if (gated_) publishTriggered(); else publishFinite(); return; }
    const bool timeout = gated_ ? gate_.timedOut(now) : !rolling_ && int32_t(now - deadline_) >= 0;
    if (mailbox_.state() == FrameMailbox::State::Capturing && timeout) abandon(DataStatus::Timeout);
}
} // namespace openosc::scope
