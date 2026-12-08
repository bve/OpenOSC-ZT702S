#pragma once
#include "openosc/acquisition/arena.hpp"
#include "openosc/acquisition/circular_progress.hpp"
#include "openosc/acquisition/frontend.hpp"
#include "openosc/acquisition/mailbox.hpp"
#include "openosc/acquisition/progress.hpp"
#include "openosc/acquisition/trigger_gate.hpp"
#include "openosc/platform/resources.hpp"

namespace openosc::scope {
// TMR3 clocks the ADC on PA7 and asks for one DMA transfer per period. One channel keeps up to 24 MS/s; above, TMR5
// runs four periods long beside it and asks four channels in turn, each with its quarter of the ring.
struct CaptureTiming {
    static constexpr uint32_t MinimumTicks = 7; // 34.3 MS/s: run_mode.hpp.
    static constexpr uint32_t SingleLaneTicks = 10;
    bool fourLanes() const { return !prescaler && period < SingleLaneTicks; }
    uint16_t prescaler = 0, period = SingleLaneTicks; // Timer ticks of one sample: (prescaler + 1) * period.
    Rational sampleRate;
    static bool calculate(uint32_t clockHz, Rational requestedRate, CaptureTiming &output);
    static bool points(uint32_t clockHz, Rational pointRate, uint32_t pointsPerTransfer, CaptureTiming &output,
                       Rational &actualPointRate);
};
// One ADC, one ring of bytes. The ADC's codes are offset binary: a frozen record is turned
// into OpenOSC's signed codes in place before anything reads it.
class CaptureDma : private TriggerSink {
public:
    CaptureDma(PeripheralResources &resources, AnalogFrontend &frontend)
        : resources_(resources), frontend_(frontend), gate_(resources) {}
    ~CaptureDma() { stop(); }
    bool start(FrameMetadata metadata, const FrontendSettings &settings, const CaptureBuffer &buffer, bool rolling = false,
               int16_t triggerLevel = 0, const TriggerSettings *trigger = nullptr);
    uint64_t rollingAvailable() const;
    CaptureProgress progress() const;
    bool acquire(FrameLease &lease) { return mailbox_.acquire(lease); }
    bool stop(bool stopClock = true);
    bool pauseTriggerWait();
    bool force();
    bool awaitingTrigger() const { return gated_ && !frozen_ && mailbox_.state() == FrameMailbox::State::Capturing && gate_.armed(); }
    void service(uint32_t nowMs);
    FrameMailbox::State state() const { return mailbox_.state(); }
    DataStatus status() const { return status_; }
    const FrameMetadata &metadata() const { return metadata_; }
    uint32_t completed() const { return completed_; }
    uint32_t misses() const { return misses_; }
    static uint32_t autoWaitMs(uint32_t samples, Rational rate);
    bool edgeless(const FrameMetadata &frame, TriggerSettings &settings) const {
        if (!edgeless_ || edgelessSequence_ != frame.sequence || edgelessTimestamp_ != frame.timestampUs) return false;
        settings = trigger_;
        return true;
    }
    static void interrupt(); // DMA1 channel 2.

private:
    void quiesce(bool stopClock);
    void abandon(DataStatus status);
    void startLanes(const CaptureTiming &timing, uint32_t mode);
    void launch(const CaptureTiming &timing);
    void orderLanes(); // Four lanes' quarters to consecutive samples, in place.
    void makeSigned();
    uint32_t laneOffset_ = 0; // Of the ADC's zero at this clock, in each byte.
    uint64_t written() const; // Bytes since the start; the caller masks interrupts.
    uint64_t written(uint32_t flags, uint32_t left) const;
    void refer(); // Ets::reference, from the armed gate.
    void triggerArmed() override;
    void triggerEvent(bool external) override;
    void freezeRecord() override;
    void publishTriggered();
    void publishFinite();
    static CaptureDma *active_;
    PeripheralResources &resources_;
    AnalogFrontend &frontend_;
    PeripheralLease lease_;
    TriggerGate gate_;
    FrameMailbox mailbox_;
    FrameMetadata metadata_;
    volatile uint32_t completed_ = 0;
    volatile DataStatus status_ = DataStatus::NoData;
    uint32_t deadline_ = 0;
    volatile uint64_t cycles_ = 0; // Completed rings.
    bool rolling_ = false, gated_ = false, fourLanes_ = false;
    volatile bool frozen_ = false;
    bool forced_ = false, comparatorEvent_ = false;
    uint32_t requestedSamples_ = 0, slack_ = 0;
    uint64_t armCursor_ = 0, eventCursor_ = 0;
    uint32_t misses_ = 0, autoSince_ = 0;
    bool autoWaiting_ = false, edgeless_ = false;
    uint32_t edgelessSequence_ = 0;
    uint64_t edgelessTimestamp_ = 0;
    TriggerSettings trigger_;
    CaptureBuffer buffer_;
    CircularProgress::Window stopped_;
};
} // namespace openosc::scope
