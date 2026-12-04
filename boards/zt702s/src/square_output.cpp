#include "openosc/generator/capabilities.hpp"
#include "openosc/generator/output.hpp"
extern "C" {
#include "board.h"
}

namespace openosc::generator {
bool Output::calculate(const Settings &settings, OutputPlan &output) {
    OutputPlan plan;
    if (!Capabilities::accepts(settings) || !TimerPlan::calculate(TimerHz, settings.frequencyHz, plan.timer, 2)) return false;
    const uint32_t period = plan.timer.reload + 1U;
    plan.pwm = true;
    plan.compare = uint32_t((uint64_t(period) * settings.dutyPermille + 500) / 1000);
    if (settings.dutyPermille && settings.dutyPermille < 1000 && (!plan.compare || plan.compare == period)) return false;
    plan.actualHz = {plan.timer.actualHz.numerator, plan.timer.actualHz.denominator};
    output = plan;
    return true;
}
bool Output::configure(const Settings &asked) {
    Settings settings = asked;
    settings.shape = Shape::Square;
    settings.level = Level::Dedicated;
    settings.squareDrive = SquareDrive::Pwm;
    OutputPlan plan;
    if (!calculate(settings, plan)) return false;
    settings_ = settings;
    plan_ = plan;
    if (enabled_) square_out(plan.timer.prescaler, plan.timer.reload, plan.compare);
    return true;
}
bool Output::enable() {
    if (enabled_) return true;
    if (!plan_.pwm && !configure(settings_)) return false;
    if (!resources_.acquire(PeripheralResources::OutputJack, lease_)) return false;
    square_out(plan_.timer.prescaler, plan_.timer.reload, plan_.compare);
    enabled_ = true;
    return true;
}
void Output::disable() {
    if (!enabled_ && !resources_.acquire(PeripheralResources::OutputJack, lease_)) return; // The serial output has it.
    square_off(); // Also at start-up, when nothing has driven the pin yet.
    lease_.release();
    enabled_ = false;
}
} // namespace openosc::generator
