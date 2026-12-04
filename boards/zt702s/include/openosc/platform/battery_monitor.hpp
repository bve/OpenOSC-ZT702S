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
private:
    power::BatteryGauge gauge_;
    uint32_t next_ = 0;
    bool loaded_ = false;
};
} // namespace openosc
