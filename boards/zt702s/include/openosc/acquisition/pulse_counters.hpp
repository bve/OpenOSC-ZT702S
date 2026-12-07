#pragma once
#include "openosc/acquisition/counter_window.hpp"
#include "openosc/acquisition/reciprocal_counter.hpp"
#include "openosc/platform/resources.hpp"

namespace openosc::scope {
// The trigger comparator's hardware counter: PA0 clocks TMR8 (16 bits, its overflows counted in software),
// windows on the core's 240 MHz cycle counter (TMR2 is left to Ets). With timed(true) a slow signal is timed instead (ReciprocalPolicy): PA0's
// EXINT line 0 interrupt stamps the edges with the 240 MHz cycle counter. There is no second channel.
class PulseCounters {
public:
    static void interrupt(); // TMR8's overflow.
    static void capture();   // EXINT line 0.
    // Above the trigger and the capture DMA (1): a reading is the edges between a window's first and last
    // stamp, so a stamp that waits for the trigger's handler on the same edge (1.3 us) is its error, tens of
    // ppm at the fast time bases where every record triggers. The handler takes 0.3 us; FastLimit bounds it.
    static constexpr unsigned CapturePriority=0;
    explicit PulseCounters(PeripheralResources &resources):resources_(resources) {}
    ~PulseCounters() { stop(); }
    bool start();
    void stop();
    void invalidate(uint32_t now);
    void service(uint32_t now);
    void timed(bool on); // Timed edges for CH1 below 5 kHz; kept across stop() and start().
    bool timing() const { return policy_.timing(); }
    const CounterSnapshot &snapshot() const { return snapshot_; }
private:
    uint32_t read(uint32_t (&counts)[2]) const;
    void filter(uint8_t level) const; // The ETR filter (CounterLadder::Filters) of each counting channel.
    void cycle(uint32_t now);         // A completed gate cycle.
    void enter(const CounterReading &gate,uint32_t now);
    void serviceTimed(uint32_t now);
    void leave(ReciprocalPolicy::Event why,uint32_t now);
    void publish(unsigned channels);
    uint32_t kernelHz_=0; // f_CK_INT of TIM2/TIM4.
    static PulseCounters *active_;
    PeripheralResources &resources_;
    PeripheralLease lease_;
    CounterWindow window_;
    ReciprocalPolicy policy_;
    EdgeLog log_; // Written by capture() while timing.
    CounterSnapshot snapshot_;
    uint32_t polledAt_=0;
    volatile uint32_t high_=0;
    bool timed_=false;
};
} // namespace openosc::scope
