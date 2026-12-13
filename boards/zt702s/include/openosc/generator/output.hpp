#pragma once
#include "openosc/generator/arbitrary.hpp"
#include "openosc/platform/resources.hpp"

namespace openosc::generator {
class BusClient {
public:
    virtual bool dacStreamStarting() = 0;
protected:
    ~BusClient() = default;
};
// ZT702S: the probe terminal beside the USB socket, TMR1's channel 1 on PA8, a 3 V logic level. A square alone
// (SquareCapabilities); any other shape asked for is kept as a square. Off it is held
// at 0 V: the 1 kHz reference, which the factory firmware always gives, is the default setting here, for the output to switch on. Same interface as upstream's DAC output.
class Output {
public:
    explicit Output(PeripheralResources &resources) : resources_(resources) {}
    void attach(BusClient &) {}
    bool configure(const Settings &settings);
    bool enable();
    void disable();
    void service() {}
    void reference(bool) {}
    void unpowered() {} // ZT706S module only (ModuleOutput).
    void powered(uint32_t) {}
    bool referenceActive() const { return false; }
    bool retime(bool enable) { return !enable || this->enable(); }
    bool suspendForClock() { disable(); return true; }
    bool clockBusy() const { return false; }
    bool offConfirmed() const { return !enabled_; }
    bool onConfirmed() const { return enabled_; }
    bool enabled() const { return enabled_; }
    bool busy() const { return false; }
    bool recovering() const { return false; }
    bool loadsBus() const { return false; }
    DataStatus status() const { return DataStatus::Ok; }
    const Settings &settings() const { return settings_; }
    const OutputPlan &plan() const { return plan_; }
    Snapshot snapshot() const {
        return {settings_, plan_, status(), enabled_, TimerHz, 0, OutputFault::None, 0, ArbitrarySource::None, 0, nullptr};
    }
    uint32_t timerHz() const { return TimerHz; }
    ArbitraryBanks::Stage beginArbitrary(const void *) { return ArbitraryBanks::Stage::Unsupported; }
    bool putArbitrary(const void *, unsigned, uint16_t) { return false; }
    enum class Commit : uint8_t { Done, Lost, Refused };
    Commit commitArbitrary(const void *, unsigned, ArbitrarySource) { return Commit::Refused; }
    void abortArbitrary(const void *) {}
    bool holdsArbitrary(const void *) const { return false; }
    const uint16_t *arbitrarySamples() const { return nullptr; }

private:
    static constexpr uint32_t TimerHz = 240000000;
    static bool calculate(const Settings &settings, OutputPlan &plan);
    PeripheralResources &resources_;
    PeripheralLease lease_; // The terminal: the meter's serial output uses it too.
    Settings settings_ = referenceSettings();
    OutputPlan plan_;
    bool enabled_ = false;
};
} // namespace openosc::generator
