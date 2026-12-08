// The trigger comparator of the ZT702S is on PB8 (EXINT line 8, high while the signal is below the threshold:
// the signal's rising edge is the pin's falling one). TMR6 makes the prefill, Auto and post-trigger delays.
#include "openosc/acquisition/ets.hpp"
#include "openosc/acquisition/record_depths.hpp"
#include "openosc/acquisition/trigger_gate.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/platform/critical_section.hpp"
#include "openosc/platform/interrupts.hpp"
#include "at32.hpp"
#include <algorithm>

extern "C" {
void EXINT9_5_IRQHandler(void) { openosc::scope::TriggerGate::exti0(); }
void TMR6_IRQHandler(void) { openosc::scope::TriggerGate::timer(); }
}
namespace openosc::scope {
using namespace at32;
TriggerGate *TriggerGate::active_ = nullptr;
namespace { constexpr uint32_t Line = 1U << 8; }

bool TriggerGate::prepare(const TriggerSettings &settings, Rational rate, uint32_t samples, uint32_t settleMs, uint32_t slack) {
    if (!settings.valid() || samples < RecordDepth::Minimum || samples > RecordDepth::Maximum || slack > samples ||
        phase_ != Phase::Idle || lease_.valid()) return false;
    clock_ = TimerClock::apb1();
    const uint32_t pre = uint64_t(samples - 1) * settings.position / 1000;
    if (!TriggerDelayPlan::sampleTicks(samples - 1, rate, clock_, recordTicks_) ||
        !TriggerDelayPlan::sampleTicks(pre + slack, rate, clock_, preTicks_) ||
        !TriggerDelayPlan::sampleTicks(samples - 1 - pre + slack, rate, clock_, postTicks_) ||
        !resources_.acquire(PeripheralResources::ScopeTrigger, lease_)) return false;
    preTicks_ += uint64_t(clock_) * (uint64_t(settleMs) + settings.videoSearchMs()) / 1000;
    settings_ = settings;
    line_ = Line;
    configureLines();
    prepared_ = true;
    return true;
}
void TriggerGate::configureLines() {
    CRM_APB1EN |= 1U << 4; // TMR6.
    gpio_mode(GPIOB, 8, CFG_IN_FLOAT);
    exint->inten &= ~Line;
    exintPorts(8) = (exintPorts(8) & ~15U) | 1U; // Port B.
    if (settings_.comparatorEdge() == Edge::Rising) { exint->rising &= ~Line; exint->falling |= Line; }
    else { exint->falling &= ~Line; exint->rising |= Line; }
    exint->ists = Line;
    linesOwed_ = true;
}
void TriggerGate::releaseLines() {
    if (phase_ != Phase::Idle || prepared_) return;
    if (linesOwed_) { exint->inten &= ~Line; exint->rising &= ~Line; exint->falling &= ~Line; exint->ists = Line; }
    linesOwed_ = false;
    lease_.release();
}
void TriggerGate::begin(TriggerSink &sink) {
    CriticalSection guard;
    if (!lease_.valid() || !prepared_ || phase_ != Phase::Idle) return;
    prepared_ = false;
    tmr6->ctrl1 = 0; tmr6->iden = 0; tmr6->ists = 0;
    sink_ = &sink; forcePending_ = false;
    active_ = this; phase_ = Phase::Filling;
    enable(IrqTmr6, 1);
    delay(preTicks_);
}
void TriggerGate::stop() {
    CriticalSection guard;
    if (!lease_.valid() && phase_ == Phase::Idle) return;
    prepared_ = false;
    tmr6->ctrl1 = 0; tmr6->iden = 0; tmr6->ists = 0;
    disable(IrqExint9_5);
    disable(IrqTmr6);
    active_ = nullptr; sink_ = nullptr; phase_ = Phase::Idle; deadlineValid_ = false; forcePending_ = false;
}
void TriggerGate::delay(uint64_t ticks) {
    delay_.begin(ticks);
    const uint64_t milliseconds = ticks / clock_ * 1000 + (ticks % clock_) * 1000 / clock_;
    deadline_ = Board::milliseconds() + uint32_t(milliseconds + 2000); deadlineValid_ = true;
    nextSpan();
}
bool TriggerGate::nextSpan() {
    TriggerDelayPlan::Span span;
    if (!delay_.next(span)) return false;
    tmr6->ctrl1 = 0; tmr6->iden = 0;
    tmr6->div = span.prescaler; tmr6->pr = span.reload;
    tmr6->swevt = 1; tmr6->cval = 0; tmr6->ists = 0;
    tmr6->iden = 1;
    tmr6->ctrl1 = (1U << 3) | 1U; // One cycle.
    return true;
}
void TriggerGate::elapsed() {
    if (!(tmr6->ists & 1)) return;
    tmr6->ists = 0;
    if (nextSpan()) return;
    tmr6->iden = 0; deadlineValid_ = false;
    if (phase_ == Phase::Filling) {
        phase_ = Phase::Armed;
        if (forcePending_ || settings_.videoSearchMs()) { forcePending_ = false; event(false); return; }
        if (sink_) sink_->triggerArmed();
        Ets::arm(); // The next comparator edge is the trigger: its phase capture starts clean.
        exint->ists = Line; // An edge from before the arming is none.
        exint->inten |= Line;
        enable(IrqExint9_5, 1);
        if (settings_.mode == TriggerMode::Auto) delay(std::clamp<uint64_t>(recordTicks_, clock_ / 50, clock_));
    } else if (phase_ == Phase::Armed) event(false);
    else if (phase_ == Phase::Post) { phase_ = Phase::Complete; if (sink_) sink_->freezeRecord(); }
}
void TriggerGate::event(bool external) {
    if (phase_ != Phase::Armed || !sink_) return;
    if (external) Ets::stamp();
    exint->inten &= ~Line;
    disable(IrqExint9_5);
    tmr6->ctrl1 = 0; tmr6->iden = 0; tmr6->ists = 0;
    phase_ = Phase::Post; sink_->triggerEvent(external); delay(postTicks_);
}
void TriggerGate::edge(uint32_t line) { if (line == line_) event(true); }
TriggerGate::Force TriggerGate::force() {
    CriticalSection guard;
    switch (phase_) {
    case Phase::Filling: forcePending_ = true; return Force::Forced;
    case Phase::Armed: event(false); return Force::Forced;
    case Phase::Post: case Phase::Complete: return Force::Triggered;
    default: return Force::Refused;
    }
}
bool TriggerGate::timedOut(uint32_t now) const { return deadlineValid_ && int32_t(now - deadline_) >= 0; }
void TriggerGate::exti0() {
    exint->ists = Line;
    if (active_) active_->edge(Line); else disable(IrqExint9_5);
}
void TriggerGate::exti15() {}
void TriggerGate::timer() { if (active_) active_->elapsed(); else { tmr6->ists = 0; tmr6->iden = 0; } }
} // namespace openosc::scope
