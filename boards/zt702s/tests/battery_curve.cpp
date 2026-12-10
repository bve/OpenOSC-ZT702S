// The battery's percent on a recorded discharge, on a computer: clang++ -std=c++20 -DOPENOSC_BOARD=702 -Iinclude ... battery_curve.cpp
// Argument: tests/discharge.bin, one cell's discharge (ADC codes of 16 bits; 1 s, 10 s, then 120 s apart).
#include "openosc/power/battery.hpp"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace openosc::power;
static std::vector<std::pair<double, double>> curve; // s, mV
static double at(double t) {
    for (size_t i = 1; i < curve.size(); ++i)
        if (t <= curve[i].first) return curve[i-1].second + (curve[i].second-curve[i-1].second)*(t-curve[i-1].first)/(curve[i].first-curve[i-1].first);
    return curve.back().second;
}
struct Device {
    BatteryGauge gauge; uint32_t now = 1000;
    void poll(double mv, bool external, bool full, int noise) {
        gauge.digital(external, full); gauge.time(now);
        gauge.sample(uint16_t((mv + (noise ? rand() % (2*noise+1) - noise : 0)) * 4166 / 5000 + .5)); now += 100;
    }
    void cable(double mv, bool full, double s) { for (int i = 0; i < s*10; ++i) poll(mv, true, full, 2); }
};
static int bad;
#define CHECK(x) do { if (!(x)) { ++bad; std::printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)
int main(int, char **argv) {
    FILE *f = fopen(argv[1], "rb"); uint16_t v;
    for (int i = 0; fread(&v, 2, 1, f) == 1; ++i) curve.push_back({i < 60 ? i : i < 120 ? 60+(i-60)*10 : 660+(i-120)*120, v*5000./4096});
    curve.push_back({10620, 3300}); curve.push_back({10700, 3275});
    const double end = 10620;
    { // In one go, from a full charge.
        Device d; d.cable(4135, true, 60); CHECK(d.gauge.state().percent == 100);
        int worst = 0, last = 101;
        for (double t = 0; t < end; t += .1) {
            d.poll(at(t), false, true, 3);
            const int p = d.gauge.state().percent, want = int(100*(1-t/end)+.5);
            if (t > 5) { worst = std::max(worst, abs(p-want)); CHECK(p <= last); last = p; }
            if (int(t*10+.5) % 6000 == 0) std::printf("%5.0f s %.3f V: %d %% (run time left %d %%), bars %d\n", t, at(t)/1000, p, want, d.gauge.state().bars);
        }
        std::printf("one go: off by %d at most; full %u s, learned %u %%\n", worst, d.gauge.curve().fullSeconds(), d.gauge.curve().learnedPercent());
        CHECK(worst <= 3); CHECK(d.gauge.curve().learnedPercent() > 97);
    }
    { // A cell of 2.5 times the run time, used for 25 minutes at a time, off in between (the voltage 30 mV up, back in 5 minutes), down to 3.6 V, twice.
        BatteryCurve::Stored kept; bool have = false;
        for (int round = 0; round < 3; ++round) {
            Device *d = new Device; if (have) CHECK(d->gauge.curve().load(kept));
            d->cable(4135, true, 60);
            double used = 0, t = 0; int worst = 0;
            while (at(t) > 3600) {
                for (double s = 0; s < 1500; s += .1, used += .1) {
                    t = used/2.5; d->poll(at(t) + (used > 1 && used >= 1500 ? 30*std::max(0., 1-s/300) : 0), false, true, 3);
                    if (s > 5) worst = std::max(worst, abs(d->gauge.state().percent - int(100*(1-t/end)+.5)));
                }
                kept = d->gauge.curve().store(); have = true; delete d; d = new Device; CHECK(d->gauge.curve().load(kept));
            }
            std::printf("large cell, charge %d: off by %d at most; full %u s (true %.0f), learned %u %%\n", round+1, worst, d->gauge.curve().fullSeconds(), end*2.5, d->gauge.curve().learnedPercent());
            if (round) { CHECK(worst <= 4); CHECK(abs(int(d->gauge.curve().fullSeconds()) - int(end*2.5)) < end*.1); }
            kept = d->gauge.curve().store(); delete d;
        }
        kept.seconds[5] ^= 1; BatteryCurve c; CHECK(!c.load(kept));
    }
    { // Charged half way only, the voltage 60 mV up and falling back: nothing learned in the first 10 minutes.
        Device d; d.cable(4135, false, 1200);
        const double t0 = 5000;
        for (double s = 0; s < 590; s += .1) d.poll(at(t0+s) + 120*std::max(0., 1-s/400), false, true, 3);
        CHECK(d.gauge.curve().learnedPercent() == 0);
        for (double s = 590; s < 1300; s += .1) d.poll(at(t0+s), false, true, 3);
        std::printf("half charge: %d %%, left %.0f %%\n", d.gauge.state().percent, 100*(1-(t0+1300)/end));
        CHECK(std::abs(d.gauge.state().percent - 100*(1-(t0+1300)/end)) <= 6);
        // Charged elsewhere while off.
        auto kept = d.gauge.curve().store(); Device e; CHECK(e.gauge.curve().load(kept));
        for (int i = 0; i < 100; ++i) e.poll(4080, false, true, 3);
        std::printf("charged in another charger: %d %%\n", e.gauge.state().percent); CHECK(e.gauge.state().percent >= 97);
    }
    { // PE3 stuck high (GitHub #12): a cell of 1.65 times the run time, charged in the device and run down, three times.
        BatteryCurve::Stored kept; bool have = false;
        const double k = 1.65;
        for (int round = 0; round < 3; ++round) {
            Device *d = new Device; if (have) CHECK(d->gauge.curve().load(kept));
            for (int i = 0; i < 6000; ++i) d->poll(4150, true, false, 2); // Charging: PC11 low.
            CHECK(d->gauge.state().percent == 99);
            for (int i = 0; i < 1200; ++i) d->poll(4140, true, true, 2);  // The charger finished, the cable still in.
            CHECK(d->gauge.state().percent == 100);
            int worst = 0, last = 101; double used = 0;
            for (; used < (end+60)*k; used += .1) { // The cable pulled: PE3 stays high, PC11 high.
                const double t = used/k;
                d->poll(at(t), true, true, 3);
                const int p = d->gauge.state().percent;
                if (used > 5) { if (round) worst = std::max(worst, abs(p - int(100*std::max(0., 1-t/end)+.5))); CHECK(p <= last); last = p; }
                if (round == 2 && int(used*10+.5) == 60000) { // Off and on again in the middle: no 100 %, and what was learned goes on.
                    kept = d->gauge.curve().store(); delete d; d = new Device; CHECK(d->gauge.curve().load(kept));
                    for (int i = 0; i < 100; ++i, used += .1) d->poll(at(used/k), true, true, 3);
                    CHECK(abs(d->gauge.state().percent - p) <= 2); last = 101;
                }
            }
            CHECK(d->gauge.state().percent <= 1); CHECK(d->gauge.state().low); CHECK(d->gauge.curve().sourceDoubted());
            std::printf("PE3 stuck, charge %d: off by %d at most; full %u s (true %.0f), learned %u %%\n", round+1, worst, d->gauge.curve().fullSeconds(), end*k, d->gauge.curve().learnedPercent());
            if (round) { CHECK(worst <= 5); CHECK(abs(int(d->gauge.curve().fullSeconds()) - int(end*k)) < end*k*.1); }
            kept = d->gauge.curve().store(); have = true; delete d;
        }
        // The line falls (USB controller Auto off) and rises again (its D+ pull-up while it probes): still doubted,
        // no 100 % (#12). Relearn battery ends the doubt.
        Device d; CHECK(d.gauge.curve().load(kept)); CHECK(d.gauge.curve().sourceDoubted());
        for (int i = 0; i < 100; ++i) d.poll(3620, false, true, 2);
        const int before = d.gauge.state().percent;
        for (int i = 0; i < 100; ++i) { d.poll(3620, true, true, 2); CHECK(d.gauge.state().percent <= before + 1); }
        CHECK(d.gauge.curve().sourceDoubted());
        d.gauge.curve().forget(); CHECK(!d.gauge.curve().sourceDoubted());
    }
    { // A sound device left on the cable, full: the cell sags to the charger's restart (150 mV) and is topped up. 100 %, no doubt.
        Device d; d.cable(4135, false, 600);
        for (int cycle = 0; cycle < 3; ++cycle) {
            for (int i = 0; i < 36000; ++i) { d.poll(4135 - 150.*i/36000, true, true, 3); if (i > 100) CHECK(d.gauge.state().percent == 100); }
            d.cable(4100, false, 300); CHECK(d.gauge.state().percent == 99);
        }
        CHECK(!d.gauge.curve().sourceDoubted());
        for (int i = 0; i < 100; ++i) d.poll(4060, false, true, 3); // And off the cable as before.
        CHECK(d.gauge.state().percent >= 97);
    }
    { // A cell charged to 4.22 V (GitHub #12): the last step reaches up to it, so percent falls from the start.
        BatteryCurve c;
        for (int round = 0; round < 2; ++round) {
            c.charged(4220, true);
            int first99 = -1;
            for (int t = 0; t <= 4000; t += 2) { // 4.22 V to 4.06 V in 4000 s, the top step's 140 mV in 3500 s.
                c.run(4220 - t * 160 / 4000, 2000);
                if (first99 < 0 && c.percent() < 100) first99 = t;
            }
            std::printf("top step, charge %d: under 100 %% after %d s\n", round + 1, first99);
            if (round) CHECK(first99 >= 0 && first99 < 300);
        }
        BatteryCurve d; CHECK(d.load(c.store())); d.charged(4220, true); // The top is kept with the curve.
        BatteryCurve::Stored kept = d.store(); BatteryCurve e; CHECK(e.load(kept));
        e.run(4150, 2000); CHECK(e.percent() < 100); CHECK(!e.sourceDoubted());
        e.forget(); e.charged(4130, true); CHECK((e.store().whole >> 4) == 4130 - 3000);
    }
    std::printf(bad ? "%d failed\n" : "all passed\n", bad); return bad != 0;
}
