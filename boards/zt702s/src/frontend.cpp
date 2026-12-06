// The ZT702S's input: range select PC4/PA3/PA6, a latching relay, coupling on PB10, the zero line's PWM on
// TMR4 channel 1 and the trigger level on DAC1 (drivers/scope.c has the registers).
#include "openosc/acquisition/frontend.hpp"
#include "openosc/acquisition/trigger_reference.hpp"
#include "openosc/platform/board.hpp"
#include "at32.hpp"
extern "C" {
#include "scope.h"
}

namespace openosc::scope {
void AnalogFrontend::initialize() { initialized_ = true; } // scope_init() ran with the display.
bool AnalogFrontend::scope(const FrontendSettings &settings, int16_t triggerLevel) {
    const bool analog = forced_ || !scopeActive_ || calibration_.generation() != generation_ || settings.range[0] != previous_.range[0] ||
                        settings.position[0] != previous_.position[0] || settings.coupling[0] != previous_.coupling[0];
    if (!analog && triggerLevel == previousLevel_) { ++applies_; return true; }
    uint16_t compare;
    if (settings.interleave || settings.range[0] >= SCOPE_RANGES || static_cast<unsigned>(settings.coupling[0]) > 1 ||
        !calibration_.offsetCompare(0, settings.range[0], settings.position[0], compare) || triggerLevel < -128 || triggerLevel > 127)
        return false;
    initialize();
    if (analog) {
        scope_set_range(int(settings.range[0]));
        scope_set_coupling(settings.coupling[0] == Coupling::Ac);
        scope_set_zero_steps(compare * 3U / 5U); // Compares run to 9999, the PWM to 6000.
    }
    if (!referenceReady_) { CRM_APB1EN |= 1U << 29; gpio_mode(GPIOA, 4, CFG_ANALOG); }
    REG32(0x40007408) = TriggerReference::dacCode(triggerLevel); // DAC1, 12 bits right aligned.
    if (!referenceReady_) { REG32(0x40007400) |= 1U; referenceReady_ = true; }
    previous_ = settings;
    previousLevel_ = triggerLevel;
    generation_ = calibration_.generation();
    scopeActive_ = true;
    if (analog) { changedAt_ = Board::milliseconds(); settling_ = true; }
    forced_ = false;
    ++applies_;
    return true;
}
// PC9 supplies the multimeter chip (measured: low, it stops sending; high, it sends again after 0.23 s and gives
// readings after 2 to 3 s, in its default function). The factory firmware switches it on at start and never off, so
// the chip stays on in every mode here too: no power-on wait on entering the DMM. Only dmm::LinkWatchdog switches it off,
// to restart a chip that went silent (multimeterOff, then multimeter after LinkWatchdog::OffMs).
namespace {
void meterSupply(bool on) { if (on) GPIO_SCR(GPIOC) = 1U << 9; else GPIO_CLR(GPIOC) = 1U << 9; }
}
void AnalogFrontend::scopeMeterPower(bool enabled) {
    scopeMeterPowered_ = enabled;
    if (enabled) meterSupply(true);                 // Off only for the watchdog: a scope keeps the chip on.
}
void AnalogFrontend::multimeterOff() { scopeActive_ = false; scopeMeterPowered_ = false; meterSupply(false); }
void AnalogFrontend::multimeter(uint16_t) { scopeActive_ = false; scopeMeterPowered_ = false; meterSupply(true); }
} // namespace openosc::scope
