#include "openosc/acquisition/pulse_counters.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/platform/critical_section.hpp"
#include "openosc/platform/interrupts.hpp"
#include "at32.hpp"

extern "C" {
void TMR8_OVF_IRQHandler(void) { openosc::scope::PulseCounters::interrupt(); }
void EXINT0_IRQHandler(void) { openosc::scope::PulseCounters::capture(); }
}
namespace openosc::scope {
using namespace at32;
PulseCounters *PulseCounters::active_=nullptr;
namespace {
constexpr uint32_t Line=1U;
// External clock mode B on the ETR pin, no prescaler; the pin is low while the signal is above the threshold,
// so its falling edges (ESP) are the signal's rising ones.
uint32_t external(uint8_t filter) { return (1U<<14)|(1U<<15)|(uint32_t(filter&15)<<8); }
void captureLine(bool on) {
    exint->inten&=~Line; exint->rising&=~Line; exint->falling&=~Line;
    if (on) { exintPorts(0)&=~15U; exint->falling|=Line; }
    exint->ists=Line;
    if (on) exint->inten|=Line;
}
}
bool PulseCounters::start() {
    if (lease_.valid()) return true;
    const uint32_t clock=TimerClock::apb1();
    kernelHz_=clock;
    if (!resources_.acquire(PeripheralResources::ScopeCounters,lease_)) return false;
    CRM_APB2EN|=1U<<13; CRM_APB1EN|=1U; // TMR8, TMR2.
    gpio_mode(GPIOA,0,CFG_IN_FLOAT);
    tmr2->ctrl1=0; tmr2->iden=0; tmr2->stctrl=0;
    tmr2->ctrl1=1U<<10; // PMEN: 32 bits.
    tmr2->div=clock/1000000-1; tmr2->pr=UINT32_MAX; tmr2->swevt=1; tmr2->ists=0;
    tmr2->ctrl1|=1;
    tmr8->ctrl1=0; tmr8->iden=0; tmr8->stctrl=0;
    tmr8->div=0; tmr8->pr=65535; tmr8->swevt=1; tmr8->ists=0;
    tmr8->stctrl=external(0);
    policy_.configure(clock); policy_.enable(timed_);
    high_=0; active_=this;
    enable(IrqTmr8Overflow,CapturePriority);
    tmr8->iden=1; tmr8->ctrl1=1;
    invalidate(Board::milliseconds());
    return true;
}
void PulseCounters::interrupt() {
    if (!(tmr8->ists&1)) return;
    tmr8->ists=~1U;
    if (active_) active_->high_=active_->high_+1;
}
void PulseCounters::capture() {
    const uint32_t stamp=DWT->CYCCNT;
    exint->ists=Line;
    if (!active_ || !active_->log_.record(stamp)) exint->inten&=~Line; // The fast guard: the foreground hands back.
}
uint32_t PulseCounters::read(uint32_t (&counts)[2]) const {
    CriticalSection guard;
    const uint32_t began=tmr2->cval;
    const uint32_t high=high_; const uint16_t low=uint16_t(tmr8->cval);
    const bool pending=tmr8->ists&1;
    const uint16_t after=pending ? uint16_t(tmr8->cval) : low;
    counts[0]=CounterWindow::extend16(high,low,pending,after);
    counts[1]=0;
    return began+uint32_t(tmr2->cval-began)/2;
}
void PulseCounters::filter(uint8_t level) const { tmr8->stctrl=external(level); }
void PulseCounters::publish(unsigned channels) {
    ++snapshot_.sequence;
    for (unsigned c=0;c<2;++c) if (channels&(1U<<c)) ++snapshot_.updates[c];
}
void PulseCounters::invalidate(uint32_t now) {
    if (!lease_.valid()) return;
    filter(0); // A cycle starts unfiltered.
    uint32_t counts[2]; const uint32_t cycles=read(counts);
    window_.begin(counts,cycles,now,1000000,kernelHz_);
    polledAt_=now;
    policy_.forget();
    for (auto &channel : snapshot_.channels) channel={};
    publish(3);
    if (!policy_.timing()) return;
    // The input may have changed (source, level, scale): the timed window starts over.
    uint32_t at;
    { CriticalSection guard; log_.restart(); at=DWT->CYCCNT; }
    policy_.restart(at,now);
}
void PulseCounters::service(uint32_t now) {
    if (!lease_.valid() || uint32_t(now-polledAt_)<10) return;
    polledAt_=now;
    const uint32_t sequence=window_.snapshot().sequence;
    uint32_t counts[2]; uint32_t cycles=read(counts);
    if (window_.observe(counts,cycles,now)) {
        // The next window, at its filter level, from counts taken after the change.
        filter(window_.filter());
        cycles=read(counts);
        window_.restart(counts,cycles,now);
    }
    if (window_.snapshot().sequence!=sequence) cycle(now);
    if (policy_.timing()) serviceTimed(now);
}
void PulseCounters::cycle(uint32_t now) {
    const CounterSnapshot &gate=window_.snapshot();
    snapshot_.channels[1]=gate.channels[1];
    if (policy_.timing()) { publish(2); return; } // CH1's gate windows count the capture's edges.
    snapshot_.channels[0]=policy_.gate(gate.channels[0],now);
    publish(3);
    if (policy_.enters(gate.channels[0],now)) enter(gate.channels[0],now);
}
void PulseCounters::enter(const CounterReading &gate,uint32_t now) {
    captureLine(false);
    log_.arm(policy_.fastTicks());
    policy_.enter(gate,DWT->CYCCNT,now);
    enable(IrqExint0,CapturePriority);
    captureLine(true);
}
void PulseCounters::serviceTimed(uint32_t now) {
    EdgeWindow window;
    if (policy_.stalled(now)) { // The tick counter may have wrapped since the last poll.
        uint32_t at;
        { CriticalSection guard; log_.restart(); at=DWT->CYCCNT; }
        policy_.restart(at,now);
        return;
    }
    {
        CriticalSection guard;
        const uint32_t at=DWT->CYCCNT; // Every logged stamp is earlier; a later edge is pending.
        window=log_.take(at,exint->ists&Line,policy_.windowTicks());
    }
    const auto event=policy_.step(window,now);
    if (event==ReciprocalPolicy::Event::Reading || event==ReciprocalPolicy::Event::Fast) {
        snapshot_.channels[0]=policy_.reading();
        publish(1);
    }
    if (event!=ReciprocalPolicy::Event::None && event!=ReciprocalPolicy::Event::Reading) leave(event,now);
}
void PulseCounters::leave(ReciprocalPolicy::Event why,uint32_t now) {
    captureLine(false);
    disable(IrqExint0);
    policy_.leave(why,now); // TMR8 counted on: its windows need no new base.
    if (why==ReciprocalPolicy::Event::Fast) return; // Its last reading stands.
    snapshot_.channels[0]=policy_.stated();
    publish(1);
}
void PulseCounters::timed(bool on) {
    timed_=on;
    policy_.enable(on);
    if (!on && lease_.valid() && policy_.timing()) leave(ReciprocalPolicy::Event::Disabled,Board::milliseconds());
}
void PulseCounters::stop() {
    if (!lease_.valid()) return;
    captureLine(false);
    disable(IrqExint0); disable(IrqTmr8Overflow);
    tmr8->ctrl1=0; tmr8->iden=0; tmr8->ists=0;
    active_=nullptr;
    lease_.release();
    policy_.reset();
    const uint32_t counts[2]={}; window_.begin(counts,0,0,0);
    for (auto &channel : snapshot_.channels) channel={};
    publish(3);
}
} // namespace openosc::scope
