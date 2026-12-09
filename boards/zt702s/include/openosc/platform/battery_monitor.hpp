#pragma once
#include "openosc/power/battery.hpp"

namespace openosc {
// ZT702S: the battery on PA1, external power on PE3, charging on PC11 (low).
class BatteryMonitor {
public:
    bool initialize();
    void poll(uint32_t now);
    const power::BatteryState &state() const { return gauge_.state(); }
    bool externalKnown() const { return gauge_.externalKnown(); }
    void trim(int gainPermille, int offsetMv) { gauge_.trim(gainPermille, offsetMv); }
    // The learned run time, kept in SETTINGS/BATTERY.CRV.
    const power::BatteryCurve &curve() const { return gauge_.curve(); }
    void save();   // At power-off, and by itself when the cable comes.
    void forget();
    // Settings > Device > Power > Battery log: a line a minute and at each change of PE3 or PC11 to LOGS/BATTERY.CSV,
    // until the next start (not kept) or LogLimit bytes. For reports like GitHub #12 without a build of their own.
    static constexpr uint32_t LogLimit = 512u << 10;
    bool logging() const { return log_; }
    void logging(bool on) { log_ = on; logPins_ = 0xff; }
private:
    void logLine(uint32_t now, bool external, bool charging, uint32_t raw);
    uint32_t logAt_ = 0;
    uint8_t logPins_ = 0xff;
    bool log_ = false;
    power::BatteryGauge gauge_;
    uint32_t next_ = 0;
    bool loaded_ = false;
};
} // namespace openosc
