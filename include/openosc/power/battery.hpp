#pragma once
#include "openosc/power/battery_curve.hpp"
#include <cstdint>

namespace openosc::power {
struct BatteryState {
    uint8_t bars=0;
    bool valid=false,low=false,external=false;
    bool full=false; // Digital charge status HIGH while PC9 is HIGH, independent of the measured level.
    uint16_t millivolts=0; // The factory ADC scale with the instrument's trim (BatteryGauge::trim): an estimate.
    uint8_t percent=0;
    bool measured=false;
};

// PC4 through the factory's divider scale: an estimate, not a calibrated reading. Levels are for a
// 1S Li-ion cell under the instrument's own load. Two separate paths from each 2 s window average:
// - bars, volts and percent follow a slow filter (about 8 s), the bars with HysteresisMv;
// - the low verdict (LowBatteryPolicy's input) takes LowWindows consecutive raw windows under LowMv, also
//   with PC9 high (it can stick high on battery, GitHub #23), and clears after LowWindows consecutive ones at
//   LowMv + HysteresisMv or more. With PC9 high, charging clears it at once and a window under NoCellMv (no
//   cell on PC4) is skipped: it keeps a verdict made and ends the runs toward one. A start-up sag of one
//   window, or the filter still settling from it, never makes the battery low.
// The instrument's display trim (Settings > Device > Power, GitHub #107) corrects the filtered value
// for bars, volts and percent: shown = factory * (1000 + gain) / 1000 + offset. Set it against an
// external meter to account for the PC4 divider and power path. The low verdict stays on the factory
// scale: no trim moves the automatic shutdown.
class BatteryGauge {
public:
#if OPENOSC_BOARD == 702 // The factory firmware goes off at 3.0 V. Its charger ends at 4.13 to 4.14 V on this scale.
    static constexpr uint16_t BarMv[4] = {3600, 3700, 3800, 3900}; // The factory firmware's; here the bars follow the percent.
    static constexpr uint16_t LowMv = 3300;
    static constexpr uint16_t FullMv = 4130;
    static constexpr uint16_t TopMv = FullMv;
#else
    static constexpr uint16_t BarMv[4] = {3520, 3660, 3810, 3960}; // At or above: 2, 3, 4, 5 bars (20/40/60/80 %).
    static constexpr uint16_t LowMv = 3400; // The factory firmware's cutoff.
    static constexpr uint16_t FullMv = 4200;
    static constexpr uint16_t TopMv = 4120; // 100 %: a full cell a few minutes off the charger, under load.
#endif
    // ZT702S: the charger lifts the cell, and off the cable its voltage comes down in minutes (measured: 4.15 V charging,
    // 4.06 after 5 s, 4.02 after 1 min, 3.94 after 8). What is left of that is taken off for bars and percent: at first
    // as much as the voltage fell at once, then falling with the time constant RestWindows. Volts stay as measured.
    // Percent and bars come from BatteryCurve, which learns the cell's run time; the trim does not touch them.
    static constexpr bool ChargeLift = OPENOSC_BOARD == 702;
    static constexpr int32_t RestWindows = 80, MaximumLiftMv = 150, ChargedOne = 1 << 20;
    static constexpr uint16_t HysteresisMv = 40;
    static constexpr uint16_t NoCellMv = 3000; // A running cell browns the meter out before this.
    static constexpr uint16_t ShownStepMv = 20; // Display deadband, except at the FullMv and TopMv boundaries.
    static constexpr unsigned Window = 20;      // Samples per average: 2 s at the 100 ms poll.
    static constexpr uint8_t LowWindows = 3;   // 6 s of consecutive raw windows for a low verdict (and to clear it).
    static constexpr int TrimGainPermille = 100, TrimOffsetMv = 250; // The trim's bounds: +-10.0 %, +-250 mV.
    static constexpr bool trimValid(int gainPermille, int offsetMv) {
        return gainPermille >= -TrimGainPermille && gainPermille <= TrimGainPermille &&
               offsetMv >= -TrimOffsetMv && offsetMv <= TrimOffsetMv;
    }

    const BatteryState &state() const { return state_; }
    // PC9 has completed its first debounce: state().external is an observation from then on.
    bool externalKnown() const { return known_; }
    // A new trim shows at once on a measured level (no deadband, no new window); out of bounds: none.
    void trim(int gainPermille, int offsetMv) {
        if (!trimValid(gainPermille, offsetMv)) gainPermille = offsetMv = 0;
        if (gainPermille == gain_ && offsetMv == offset_) return;
        gain_ = int8_t(gainPermille); offset_ = int16_t(offsetMv);
        if (state_.measured) show(uint16_t((filtered_+8)/16), true);
    }
    void digital(bool external,bool chargeStatusHigh) {
        const uint8_t bits=uint8_t(external)|(uint8_t(chargeStatusHigh)<<1);
        if (bits!=candidate_) { candidate_=bits; stable_=1; }
        else if (stable_<11) ++stable_;
        if (stable_==11) {
            known_=true;
            if (state_.external!=external) { sum_=0; averaged_=0; lowRun_=clearRun_=0; // A new power path: a fresh verdict.
                restart_=OPENOSC_BOARD==702; } // Its charger lifts the cell by 0.1 V and more: no average over both.
            // A plug-in ends a countdown at once; with PC9 stuck high it shows only as charging.
            if (external && (!state_.external || !chargeStatusHigh)) { lowRun_=clearRun_=0; low_=state_.low=false; }
            state_.external=external; state_.full=external && chargeStatusHigh;
            if (!state_.measured) { lowRun_=clearRun_=0; low_=false; }
        }
    }
#if OPENOSC_BOARD == 702
    BatteryCurve &curve() { return curve_; }
    const BatteryCurve &curve() const { return curve_; }
    void time(uint32_t now) { now_=now; } // Before sample().
    // PE3 is not proven VBUS either: on one device it stayed high on battery (GitHub #12), and "external, charger
    // idle" then held 100 % down to the low cutoff, with nothing learned. A TP4056 with a source starts again about
    // 150 mV under its end voltage (PC11 goes low). A cell that falls SagMv under the highest level seen that way,
    // or under NoSourceMv, with PC11 still high has no source: the line is doubted from then on (kept with the
    // curve). Doubted, "external, charger idle" counts as on battery: percent from the curve, and the run time is
    // learned. PC11 low is still a charge. The doubt stays: PE3 falling
    // proves nothing, since with USB controller Auto it falls whenever the controller is off and rises again
    // from the controller's own D+ pull-up while it probes (#12), which briefly showed 100 % again.
    static constexpr int32_t SagMv = 200, NoSourceMv = 3900, LeaveMv = 40;
    static constexpr uint8_t SagWindows = 15; // 30 s.
#endif
    void sample(uint16_t raw) {
        if (raw>4095) return;
        sum_+=raw;
        if (++averaged_<Window) return;
        const int32_t mv=int32_t(sum_*AdcScaleMv/AdcScaleCounts/Window);
        sum_=0; averaged_=0;
        const bool restart=restart_ || !state_.measured; restart_=false;
        if (ChargeLift && restart) {
            const int32_t step=state_.measured && !state_.external ? filtered_/16-mv : 0; // What the charger's current lifted.
            lift_=(step<0 ? 0 : step>MaximumLiftMv ? MaximumLiftMv : step)*16*(charged_/64)/(ChargedOne/64);
        }
        filtered_=!restart ? filtered_+(mv*16-filtered_)/4 : mv*16; // 1/16 mV; about 8 s to settle.
        if (!state_.measured) { lowRun_=clearRun_=0; low_=false; }
        if (state_.external && !state_.full) { lowRun_=clearRun_=0; low_=false; } // Charging: a flat cell on precharge reads under LowMv for minutes.
        else if (!state_.external || mv>=NoCellMv) qualify(mv);
        else { lowRun_=clearRun_=0; } // No cell on PC4: no verdict, and the runs around it are not consecutive.
        if (ChargeLift) { // Toward 1 while charging, toward 0 without.
            if (!state_.measured) charged_=state_.external && !state_.full ? ChargedOne : 0;
            else charged_+=((state_.external && !state_.full ? ChargedOne : 0)-charged_)/RestWindows;
            lift_=lift_*(RestWindows-1)/RestWindows;
        }
#if OPENOSC_BOARD == 702
        const int32_t rested=(filtered_-lift_)/16;
        const bool done=state_.external && state_.full; // PE3 high and the charger idle: on the cable and full, or PE3 stuck.
        if (!done) { peak_=0; sagRun_=0; }
        else if (rested>peak_) peak_=rested;
        if (state_.external && !(done && curve_.sourceDoubted())) {
            curve_.charged(rested,state_.full); charger_=true; full_=state_.full;
            if (done) {
                sagRun_=rested<peak_-SagMv || rested<NoSourceMv ? uint8_t(sagRun_+1) : 0;
                if (sagRun_>=SagWindows) { // No source: on battery from here, the step under way not a whole one.
                    curve_.doubtSource(true); curve_.charged(rested,false); charger_=false;
                }
            }
        } else if (charger_) { // Off the cable. With PE3 doubted: the charger finished, and the cell has to leave its end voltage first.
            curve_.charged(rested,done || full_);
            if (!done || rested<peak_-LeaveMv) charger_=false;
        }
        else if (!state_.measured) curve_.start(rested);
        else curve_.run(rested,now_-level_>10000 ? 10000 : now_-level_);
        level_=now_;
#endif
        show(uint16_t((filtered_+8)/16), !state_.valid || restart);
    }
    static uint8_t percent(uint32_t millivolts) {
        // Run time left on a ZT703S discharge (FFT at full rate, 5.8 h to LowMv).
        static constexpr struct { uint16_t mv; uint8_t pct; } curve[]={
            {LowMv,0},{3450,8},{3500,16},{3550,25},{3600,33},{3650,39},{3700,47},{3750,52},{3800,59},{3850,66},
            {3900,72},{3950,79},{4000,89},{4050,96},{TopMv,100}};
        if (millivolts<=curve[0].mv) return 0;
        for (unsigned i=1;i<sizeof curve/sizeof curve[0];++i)
            if (millivolts<curve[i].mv)
                return uint8_t(curve[i-1].pct+(millivolts-curve[i-1].mv)*(curve[i].pct-curve[i-1].pct)/(curve[i].mv-curve[i-1].mv));
        return 100;
    }
private:
    static constexpr uint32_t AdcScaleMv = 5000, AdcScaleCounts = 4166;
    // The nearest ADC code to 4.20 V converts back to 4199 mV on the factory scale.
    static constexpr uint32_t FullCode = (FullMv * AdcScaleCounts + AdcScaleMv / 2) / AdcScaleMv;
    static constexpr uint16_t FullCodeMv = FullCode * AdcScaleMv / AdcScaleCounts;
    static uint8_t level(int32_t mv) {
        uint8_t bars=1;
        for (auto threshold:BarMv) if (mv>=threshold) ++bars;
        return bars;
    }
    void qualify(int32_t raw) { // The raw window's verdict, independent of the filter.
        lowRun_=raw<LowMv ? uint8_t(lowRun_<LowWindows ? lowRun_+1 : LowWindows) : 0;
        clearRun_=raw>=LowMv+HysteresisMv ? uint8_t(clearRun_<LowWindows ? clearRun_+1 : LowWindows) : 0;
        if (lowRun_>=LowWindows) low_=true;
        else if (clearRun_>=LowWindows) low_=false;
    }
    uint16_t corrected(uint16_t factory) const {
        const int32_t mv = (int32_t(factory) * (1000 + gain_) + 500) / 1000 + offset_;
        return uint16_t(mv < 0 ? 0 : mv);
    }
    // `factory`: the filtered level on the factory scale; fresh: shown as it is (a first level, a new trim).
    void show(uint16_t factory, bool fresh) {
        if (factory == FullCodeMv) factory = FullMv;
        const uint16_t mv = corrected(factory);
        if (fresh) {
            state_.bars=level(mv);
            state_.millivolts=mv;
        } else {
            const uint8_t up=level(mv-HysteresisMv), down=level(mv+HysteresisMv);
            if (up>state_.bars) state_.bars=up;
            else if (down<state_.bars) state_.bars=down;
            // Crossing 4.20 V (full) or TopMv (100 %) shows at once: the deadband would hold the step before it.
            const bool fullChanged = (mv >= FullMv) != (state_.millivolts >= FullMv) || (mv >= TopMv) != (state_.millivolts >= TopMv);
            if (fullChanged || mv>=state_.millivolts+ShownStepMv || mv+ShownStepMv<=state_.millivolts) state_.millivolts=mv;
        }
        state_.low=low_;
#if OPENOSC_BOARD == 702
        state_.percent=state_.full && !curve_.sourceDoubted() ? 100 : curve_.percent();
        state_.bars=uint8_t(state_.percent>=80 ? 5 : state_.percent/20+1);
#else
        state_.percent=percent(state_.millivolts);
#endif
        if (state_.external && !state_.full && state_.percent==100) state_.percent=99; // Charging until PC11 says full.
        state_.valid=state_.measured=true;
    }
    BatteryState state_;
    uint8_t candidate_=0,stable_=0,averaged_=0;
    int8_t gain_=0;
    int16_t offset_=0;
    uint32_t sum_=0;
    int32_t filtered_=0, charged_=0, lift_=0; // lift_: 1/16 mV.
    uint8_t lowRun_=0,clearRun_=0;
    bool low_=false,known_=false,restart_=false;
#if OPENOSC_BOARD == 702
    BatteryCurve curve_;
    int32_t peak_=0; // The highest level with PE3 high and the charger idle.
    uint8_t sagRun_=0;
    uint32_t now_=0,level_=0; // ms; level_: of the last window.
    bool charger_=false,full_=false; // The window before: on the cable, the charger finished.
#endif
};

class LowBatteryPolicy {
public:
    struct State { bool warning=false,powerOff=false; };
    State poll(const BatteryState &battery,uint32_t now) {
        if (!battery.valid || !battery.low) { active_=false; return {}; }
        if (!active_) { active_=true; began_=retryAt_=now; warned_=offSent_=false; }
        State result;
        if (!warned_ && uint32_t(now-began_)>=40000) { result.warning=true; warned_=true; }
        if (uint32_t(now-began_)>=60000 && (!offSent_ || uint32_t(now-retryAt_)>=5000)) {
            result.powerOff=true; offSent_=true; retryAt_=now;
        }
        return result;
    }
private:
    uint32_t began_=0,retryAt_=0;
    bool active_=false,warned_=false,offSent_=false;
};
} // namespace openosc::power
