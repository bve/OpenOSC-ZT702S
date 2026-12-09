#pragma once
#include <cstddef>
#include <cstdint>

namespace openosc::power {
// What is left in the cell, from the time each 20 mV of its voltage last (ZT702S). The first times are a full
// discharge in the multimeter view. The instrument's own replace them step by step, over any number of power
// cycles: a step counts once the voltage went through all of it without a charge. Steps not seen yet keep the
// first times, scaled by what the seen ones showed. Percent is run time left, at the use the steps saw.
class BatteryCurve {
public:
    static constexpr unsigned Steps = 40;
    static constexpr int32_t LowMv = 3300, StepMv = 20;
    static constexpr uint32_t SettleMs = 600000; // After a charge that was not complete the voltage falls by itself: nothing is learned.
    static constexpr int32_t RiseMv = 40, ChargedMv = 100; // Rises: for AcceptMs, or at power-on (charged while it was off).
    static constexpr uint32_t AcceptMs = 900000;
    struct Stored { // BATTERY.CRV
        uint32_t magic = Magic;
        uint16_t seconds[Steps]{};  // 0: not seen.
        uint16_t lowest = 0, whole = 0; // whole, bit 1: the external power line is doubted (sourceDoubted).
        uint32_t elapsed = 0, settle = 0;
        uint32_t check = 0;
    };

    bool load(const Stored &from) {
        if (from.magic != Magic || from.check != sum(from) || from.lowest > 5000) return false;
        s_ = from;
        doubted_ = from.whole & 2;
        s_.whole &= 1;
        known_ = from.lowest != 0;
        return true;
    }
    const Stored &store() {
        out_ = s_;
        out_.whole = uint16_t((s_.whole ? 1 : 0) | (doubted_ ? 2 : 0));
        out_.check = sum(out_);
        return out_;
    }
    // The external power line stayed high with no source behind it (GitHub #12). Kept with the curve, so the next
    // power-on does not start at 100 % again; over when the line is seen to fall.
    bool sourceDoubted() const { return doubted_; }
    void doubtSource(bool doubted) { doubted_ = doubted; }
    void forget() { for (auto &s : s_.seconds) s = 0; s_.whole = 0; s_.elapsed = 0; }

    // On the cable, and as it comes off. full: the charger had finished.
    void charged(int32_t mv, bool full) {
        s_.lowest = clamp(mv); s_.elapsed = 0; s_.whole = full; s_.settle = full ? 0 : SettleMs;
        above_ = 0; known_ = true;
    }
    // The first level after power-on, on battery.
    void start(int32_t mv) { if (!known_ || mv >= s_.lowest + ChargedMv) charged(mv, false); }
    // Each further level on battery, `ms` after the one before.
    void run(int32_t mv, uint32_t ms) {
        if (s_.settle > ms) s_.settle -= ms;
        else if (s_.settle) { s_.settle = s_.elapsed = s_.whole = 0; }
        else s_.elapsed += ms;
        if (mv < s_.lowest) {
            const int from = step(s_.lowest), to = step(mv);
            if (to != from && !s_.settle) {
                if (s_.whole && from >= 0) learn(unsigned(from), s_.elapsed / 1000);
                s_.whole = to == from - 1; // Entered at its top.
                s_.elapsed = 0;
            }
            s_.lowest = clamp(mv); above_ = 0;
        } else if (mv < s_.lowest + RiseMv) above_ = 0;
        else if ((above_ += ms) >= AcceptMs) charged(mv, false);
    }

    uint8_t percent() const {
        const uint32_t total = fullSeconds();
        const int at = step(s_.lowest);
        if (at < 0 || !total) return 0;
        const uint32_t ratio = scale();
        uint32_t left = seconds(unsigned(at), ratio) * uint32_t(s_.lowest - LowMv - at * StepMv) / StepMv;
        if (at == int(Steps) - 1 && s_.lowest >= LowMv + int(Steps) * StepMv) left = seconds(Steps - 1, ratio);
        for (int i = 0; i < at; ++i) left += seconds(unsigned(i), ratio);
        const uint32_t p = (left * 100 + total / 2) / total;
        return uint8_t(p > 100 ? 100 : p);
    }
    uint32_t fullSeconds() const { // A full charge, in run time.
        const uint32_t ratio = scale();
        uint32_t all = 0;
        for (unsigned i = 0; i < Steps; ++i) all += seconds(i, ratio);
        return all;
    }
    unsigned learnedPercent() const { // Of the first curve's time.
        uint32_t all = 0, seen = 0;
        for (unsigned i = 0; i < Steps; ++i) { all += First[i]; if (s_.seconds[i]) seen += First[i]; }
        return (seen * 100 + all / 2) / all;
    }
private:
    static constexpr uint32_t Magic = 0x31564342; // "BCV1"
    static constexpr uint16_t First[Steps] = {
        70, 70, 70, 70, 70, 70, 76, 98, 103, 119, 117, 144, 146, 179, 184, 234, 250, 298, 379, 402,
        466, 506, 502, 517, 575, 655, 698, 855, 683, 585, 411, 318, 240, 170, 108, 75, 51, 36, 14, 1}; // s from 3.30 V up: 2000 mAh cell of 2023, measured 2026-12-04 to 3.44 V, the rest extrapolated.
    static int step(int32_t mv) {
        if (mv < LowMv) return -1;
        const int i = int((mv - LowMv) / StepMv);
        return i < int(Steps) ? i : int(Steps) - 1;
    }
    static uint16_t clamp(int32_t mv) { return uint16_t(mv < 1 ? 1 : mv > 5000 ? 5000 : mv); }
    static uint32_t sum(const Stored &s) { // FNV-1a over all before `check`.
        uint32_t h = 2166136261U;
        for (size_t i = 0; i < offsetof(Stored, check); ++i) h = (h ^ reinterpret_cast<const uint8_t *>(&s)[i]) * 16777619U;
        return h;
    }
    void learn(unsigned i, uint32_t seconds) {
        if (seconds < 1) seconds = 1;
        if (seconds > 60000) seconds = 60000;
        s_.seconds[i] = uint16_t(s_.seconds[i] ? (s_.seconds[i] + seconds + 1) / 2 : seconds);
    }
    uint32_t scale() const { // 1/1024: seen against first, a tenth of the first curve counting as seen unchanged.
        uint32_t all = 0, first = 0, seen = 0;
        for (unsigned i = 0; i < Steps; ++i) { all += First[i]; if (s_.seconds[i]) { first += First[i]; seen += s_.seconds[i]; } }
        return uint32_t((uint64_t(seen + all / 10) << 10) / (first + all / 10));
    }
    uint32_t seconds(unsigned i, uint32_t ratio) const { return s_.seconds[i] ? s_.seconds[i] : uint32_t((uint64_t(First[i]) * ratio) >> 10); }

    Stored s_, out_;
    uint32_t above_ = 0;
    bool known_ = false, doubted_ = false;
};
} // namespace openosc::power
