// The platform layer of the ZT702S (AT32F403A) under OpenOSC's platform headers: board, clock, power, keys,
// watchdog, battery, temperature and the way into the factory bootloader. The registers are in the C drivers.
#include "openosc/platform/control_latch.hpp"
#include "openosc/platform/battery_monitor.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/platform/clocks.hpp"
#include "openosc/platform/dma_memory.hpp"
#include "openosc/platform/input.hpp"
#include "openosc/platform/input_service.hpp"
#include "openosc/platform/mcu_temperature.hpp"
#include "openosc/platform/power.hpp"
#include "openosc/platform/recovery_request.hpp"
#include "openosc/platform/self_install.hpp"
#include "openosc/platform/soft_off.hpp"
#include "openosc/platform/system_reset.hpp"
#include "openosc/platform/watchdog.hpp"
#include "openosc/storage/layout.hpp"
#include "ff.h"
#include <cstdio>
#include <cstring>
#include <strings.h>
extern "C" {
#include "board.h"
#include "lcd.h"
#include "loader.h"
#include "mon.h"
#include "scope.h"
#include "usbcdc.h"
}

extern "C" {
volatile openosc::Diagnostics boot_diagnostics = {};
uint32_t HAL_GetTick(void) { return millis(); }
volatile uint32_t board_sleep_always, board_slept_us, board_sleeps; // For tools/: sleep with USB connected too; time asleep.
void board_tick(uint32_t now) { openosc::InputService::tick(now); } // board.c: the 1 ms interrupt.
}

namespace openosc {
namespace {
bool threadContext() { return !__get_IPSR() && !__get_PRIMASK(); }
void feed() { WDT_CMD = 0xAAAA; }
WatchdogPolicy policy_;
uint32_t status_ = 0;
} // namespace

// ---- board ----
bool Board::initialize(bool) {
    boot_diagnostics.magic = 0x4f534342;
    boot_diagnostics.stage = 1;
    Watchdog::start();
    *reinterpret_cast<volatile uint32_t *>(0xE000EDFC) |= 1U << 24; // DEMCR: the cycle counter's unit on.
    DWT->CYCCNT = 0;
    DWT->CTRL |= 1;
    Keypad::initialize();
    boot_diagnostics.stage = 2;
    return clock_from_hext; // Without the crystal there is neither the sample clock nor USB.
}
void Board::configurePe10(bool) {}
void Board::service() {
    Watchdog::service(millis(), reinterpret_cast<uintptr_t>(__builtin_return_address(0)));
    ++boot_diagnostics.heartbeat;
}
uint32_t Board::milliseconds() { return millis(); }
// Timers, DMA and interrupts go on, and on this chip the DWT's cycle counter too (measured, tools/sleeptest.py).
void Board::sleep() {
    const uint32_t before = DWT->CYCCNT;
    __asm volatile("dsb; wfi; isb");
    board_slept_us = board_slept_us + (DWT->CYCCNT - before) / (SystemCoreClock / 1000000);
    board_sleeps = board_sleeps + 1;
}
void Board::delay(uint32_t ms) {
    const auto start = milliseconds();
    while (milliseconds() - start < ms) service();
}

// One clock: the factory's 240 MHz. Profile 0 stands for it.
bool ClockControl::configure(bool) { return true; }
bool ClockControl::configureDisplayClock() { return true; }
uint32_t ClockControl::activeMode() { return 0; }
uint16_t ControlLatch::applied() { return 0; } // No shift register: the ZT706S generator's power follow-up stays off.
bool ClockControl::selectPerformance(uint32_t) { return true; }

// ---- keys ----
void Keypad::initialize() { keys_init(); }
uint32_t Keypad::read() {
    // keys_read()'s bits in the order of board_keys (board.c).
    static constexpr uint16_t Map[NUM_KEYS] = {F1, F2, Up, F4, Mode, AutoRange, Left, Menu, Down, Right, F3, HoldSave, Relative};
    static uint32_t seenUp = 0; // A key held since power-on (the power key) counts only after its release.
    const uint32_t raw = keys_read();
    seenUp |= ~raw;
    uint32_t value = 0;
    for (unsigned i = 0; i < NUM_KEYS; ++i)
        if ((raw & seenUp) >> i & 1) value |= Map[i];
    boot_diagnostics.keys = value;
    return value;
}
uint32_t Keypad::pressed() { return 0; } // Recovery's.

// ---- watchdog: board_init runs it (about 6 s); it is fed only while OpenOSC's policy sees progress ----
void Watchdog::start() {
    status_ = Configured;
    policy_.begin(millis());
    boot_diagnostics.watchdog = status_;
}
void Watchdog::service(uint32_t now, uintptr_t caller) {
    if (!threadContext()) return;
    if (policy_.feeds(now)) { feed(); return; }
    if (status_ & (Stalled | Halted)) return;
    status_ |= Stalled;
    boot_diagnostics.watchdog = status_;
    boot_diagnostics.lastPc = uint32_t(caller);
}
void Watchdog::heartbeat() { if (threadContext()) { policy_.heartbeat(millis()); status_ &= ~uint32_t(Stalled); } }
void Watchdog::progress() { if (threadContext()) policy_.progress(millis()); }
void Watchdog::expect(uint32_t ms) { if (threadContext()) policy_.expect(millis(), ms); }
// Said on the display, then off: the power key alone would not answer a stopped program.
[[noreturn]] void Watchdog::fatal(uint32_t error) {
    char text[40] = " start-up failed, error ";
    fmt_u(text + 24, error, 3);
    shut_down(text);
    while (true) {}
}
[[noreturn]] void Watchdog::stackOverflow(uint32_t) {
    shut_down(" stack overflow: switching off          ");
    while (true) {}
}
extern "C" void lvgl_failed() {
    shut_down(" out of display memory: switching off   ");
    while (true) {}
}
void Watchdog::terminalFeed() { feed(); }
uint32_t Watchdog::status() { return status_; }
const WatchdogPolicy &Watchdog::policy() { return policy_; }
void ResetDiagnostics::capture(bool) {}

// ---- power ----
namespace {
unsigned percent_ = 50;
bool lit_ = false;
// PB11 switches the backlight's supply (measured: low, the screen goes dark at once and comes back as it was; the
// display keeps its contents). The factory firmware sets it once at start and only dims; here the supply also goes
// off whenever the light is at 0: the backlight timeout's idle level 0, a display switched off, power-off.
void lightUp() {
    const bool on = lit_ && percent_;
    if (on) GPIO_SCR(GPIOB) = 1U << 11;
    scope_backlight_permille(on ? percent_ * 10 : 0);
    if (!on) GPIO_CLR(GPIOB) = 1U << 11;
}
}
void PowerControl::brightness(unsigned percent) {
    percent_ = percent > 100 ? 100 : percent;
    if (lit_) lightUp();
}
void PowerControl::retime() {}
void PowerControl::backlight(bool enabled) {
    lit_ = enabled;
    lightUp();
}
// PC14 low lets the supply go as soon as the key is up. With external power the MCU may keep running:
// dark, and the key held again for a second restarts it.
[[noreturn]] void PowerControl::powerOff() {
    backlight(false);
    usbcdc_detach();
    power_off();
    SoftOff off;
    for (uint32_t last = millis();;) {
        feed();
        if (millis() == last) continue;
        ++last;
        if (off.tick(keys_read() >> KEY_POWER & 1)) {
            power_hold_early();
            SystemReset::now();
        }
    }
}

// ---- battery ----
namespace { constexpr const char *CurveFile = "/openosc/SETTINGS/BATTERY.CRV"; }
void BatteryMonitor::save() {
    FIL file;
    UINT written;
    if (f_open(&file, CurveFile, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
    f_write(&file, &gauge_.curve().store(), sizeof(power::BatteryCurve::Stored), &written);
    f_close(&file);
}
void BatteryMonitor::forget() { gauge_.curve().forget(); save(); }
bool BatteryMonitor::initialize() {
    gpio_mode(GPIOE, 3, CFG_IN_FLOAT);
    gpio_mode(GPIOC, 11, CFG_IN_FLOAT);
    batt_adc_init();
    return true;
}
void BatteryMonitor::poll(uint32_t now) {
    if (int32_t(now - next_) < 0) return;
    next_ = now + 100;
    if (!loaded_) { // The volume is mounted by now; a missing or damaged file leaves the first curve.
        loaded_ = true;
        FIL file;
        UINT read = 0;
        power::BatteryCurve::Stored stored;
        if (f_open(&file, CurveFile, FA_READ) == FR_OK) {
            if (f_read(&file, &stored, sizeof stored, &read) == FR_OK && read == sizeof stored) gauge_.curve().load(stored);
            f_close(&file);
        }
    }
    const bool external = GPIO_IDT(GPIOE) >> 3 & 1, charging = !(GPIO_IDT(GPIOC) >> 11 & 1);
    const bool before = gauge_.state().external, measured = gauge_.state().measured;
    gauge_.digital(external, !charging);
    if (measured && !before && gauge_.state().external) save(); // What this run taught, before anything can cut the power.
    const uint32_t raw = batt_adc_read();
    gauge_.time(now);
    // Half the cell's voltage against 2.5 V (the chip's 1.2 V reads 1974). The factory firmware multiplies by 1.015 what
    // its shorter sampling loses. The gauge takes codes of OpenOSC's other boards (mV * 4166 / 5000).
    if (raw < 4096) gauge_.sample(uint16_t(raw * 4166U / 4096U));
    if (log_) logLine(now, external, charging, raw);
}
void BatteryMonitor::logLine(uint32_t now, bool external, bool charging, uint32_t raw) {
    const uint8_t pins = uint8_t(external | charging << 1);
    if (int32_t(now - logAt_) < 0 && pins == logPins_) return;
    logAt_ = now + 60000; logPins_ = pins;
    const auto &b = gauge_.state();
    const auto &c = gauge_.curve().store();
    char line[128];
    const int n = std::snprintf(line, sizeof line, "%lu,%lu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%lu,%u,%u\r\n",
        (unsigned long)(now / 1000), raw < 4096 ? (unsigned long)(raw * 5000U / 4096U) : 0UL, unsigned(b.millivolts), unsigned(b.percent),
        unsigned(b.bars), unsigned(external), unsigned(!charging), unsigned(b.external), unsigned(b.full), unsigned(b.low),
        unsigned(c.lowest), unsigned(c.whole & 1), (unsigned long)(c.settle / 1000), gauge_.curve().learnedPercent(),
        unsigned(gauge_.curve().sourceDoubted()));
    if (n <= 0 || size_t(n) >= sizeof line) return;
    static constexpr char Head[] = "s,raw_mv,shown_mv,percent,bars,PE3,PC11,external,full,low,lowest_mv,whole,settle_s,learned,pe3_doubted\r\n";
    char path[40];
    std::snprintf(path, sizeof path, "%s/BATTERY.CSV", storage::Layout::Logs);
    FIL file;
    UINT written;
    f_mkdir(storage::Layout::Logs);
    if (f_open(&file, path, FA_WRITE | FA_OPEN_APPEND) != FR_OK) return;
    if (f_size(&file) >= LogLimit) log_ = false; // Full: the log ends, the file stays.
    else {
        if (!f_size(&file)) f_write(&file, Head, sizeof Head - 1, &written);
        f_write(&file, line, UINT(n), &written);
    }
    f_close(&file);
}

// ---- temperature: ADC1's internal sensor (channel 16), typical values of the AT32F403A's data sheet ----
std::optional<int16_t> McuTemperature::captureStartup() { return poll(millis(), true); }
std::optional<int16_t> McuTemperature::poll(uint32_t now, bool enabled) {
    if (!enabled) { reading_.reset(); state_ = State::Off; return {}; }
    if (state_ == State::Idle && now - startedAt_ < 1000) return reading_;
    startedAt_ = now;
    state_ = State::Idle;
    const uint32_t raw = temp_adc_read();
    // 1.28 V at 25 degrees and 4.2 mV more per degree (the core awake reads warmer than asleep), 2.5 V reference: in tenths. Parts differ by up to 20 degrees.
    if (raw < 4096) reading_ = int16_t(250 + (int32_t(raw * 250000U / 4096U) - 128000) * 10 / 420);
    else reading_.reset();
    return reading_;
}
bool McuTemperature::stop() { return true; }

// ---- "Recovery" is the factory bootloader's USB disk ----
RecoveryRequest::Request RecoveryRequest::take() { return {}; }
bool RecoveryRequest::update(char *name, unsigned size) {
    DIR dir; FILINFO info, newest{};
    if (f_opendir(&dir, storage::Layout::Update) != FR_OK) return false;
    const auto stamp = [](const FILINFO &f) { return uint32_t(f.fdate) << 16 | f.ftime; };
    while (f_readdir(&dir, &info) == FR_OK && info.fname[0]) {
        const size_t n = std::strlen(info.fname);
        if (!(info.fattrib & AM_DIR) && n > 4 && !strcasecmp(info.fname + n - 4, ".ZTK") &&
            (!newest.fname[0] || stamp(info) >= stamp(newest))) newest = info;
    }
    f_closedir(&dir);
    return newest.fname[0] && size_t(std::snprintf(name, size, "%s", newest.fname)) < size;
}
// Before the volume goes: the newest .ZTK in /openosc/UPDATE (copied there over USB or the Wireless Module's file
// access). Its install confirmed (`install` set), OpenOSC writes it itself (self_install); else it moves into the
// bootloader's folder, which installs it once its disk is left with F2.
void RecoveryRequest::post(const char *install) {
    static constexpr char Target[] = "/firmware/ZOYI-702S-FW-V90.ZTK";
    char name[FF_MAX_LFN + 1], from[FF_MAX_LFN + 20];
    if (!update(name, sizeof name)) return;
    const auto prepared = install ? self_install::prepare(name) : self_install::Prepared::Unchecked;
    if (prepared == self_install::Prepared::Ready) return;
    std::snprintf(from, sizeof from, "%s/%s", storage::Layout::Update, name);
    if (prepared == self_install::Prepared::Broken) { // Damaged or cut short: not for the bootloader, whose F2 would install it.
        f_unlink(from);
        f_unlink(Target); // An earlier one there would be installed instead.
        return;
    }
    f_mkdir("/firmware");
    f_unlink(Target);
    f_rename(from, Target);
}
[[noreturn]] void RecoveryRequest::restart(const char *) {
    if (self_install::prepared()) { // The USB device detached while its code is still there.
        usbcdc_detach();
        delay_ms(600);
        self_install::run();
    }
    to_bootloader();
    // Back only when the RAM option (EOPB0) is 96 KiB: the hand-over words would lie outside the RAM. Its message stays
    // a while, then the device goes off as on the power key; looping here would keep the power on with the keys dead.
    delay_ms(3000);
    shut_down(" no USB disk with 96K RAM: switching off");
    while (true) {}
}
bool RecoveryRequest::installSupported() { return false; }
} // namespace openosc
