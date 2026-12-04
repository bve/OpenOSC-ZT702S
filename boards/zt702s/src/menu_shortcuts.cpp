#include "openosc/application/controller.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/platform/input.hpp"
#include "openosc/ui/editors/scope_actions.hpp"

namespace openosc {
bool ApplicationController::menuShortcuts(ui::SoftKeys &keys) const {
    if (state_.settingsOpen || navigator_.mode() != ui::PropertyNavigator::Mode::Browse) return false;
    const bool analyze = panel_ == Panel::Analyze;
    if (!analyze && panel_ != Panel::Channel && panel_ != Panel::Trigger && panel_ != Panel::Display && panel_ != Panel::Meter) return false;
    if (panel_ != Panel::Meter) keys.keys[0] = {"Measure", "Vpp, RMS..", true};
    if (analyze) {
        const auto mode = view_.waveform().options().mode;
        keys.keys[1] = {"FFT", mode == plot::Mode::Spectrum ? "On" : mode == plot::Mode::SpectrumOverlay ? "With trace" : "Off", true};
    } else keys.keys[1] = {"Generator", data_.generator().enabled() ? "On" : "Off", true};
    keys.keys[2] = {"Device", "Settings", true};
    return true;
}
bool ApplicationController::menuShortcut(uint32_t keys, uint32_t now) {
    ui::SoftKeys shown;
    if (!(keys & (Keypad::F1 | Keypad::F2 | Keypad::F3)) || !menuShortcuts(shown)) return false;
    if (keys & Keypad::F3) {
        panel_ = Panel::None;
        state_.settingsOpen = true;
        settingsMenu_.open();
        navigator_.reset();
        showSettings();
    } else if (keys & Keypad::F2) {
        if (panel_ == Panel::Analyze) nextSpectrum(now);
        else if (selectMode(MeasurementMode::Generator, now) == ModeChange::Refused)
            view_.notify(Tooltip::Critical, tr(TextId::MsgCannotSwitchMeasurementHardware), now);
    } else if (shown.keys[0].live) {
        analyzeRow_ = panel_ == Panel::Analyze ? unsigned(ui::ScopeActions::Measurements) : ~0U; // Where Back goes.
        measurementEditor_.begin(prefs_.scope.measurements, view_.channelView());
        openPanel(Panel::Measurements, measurementEditor_);
    }
    return true;
}
// Off, the spectrum alone, the spectrum with the trace; the menu closes to show it.
void ApplicationController::nextSpectrum(uint32_t now) {
    plotControls_.options = view_.waveform().options();
    plotControls_.channel = selectedChannel_;
    plotControls_.enabled[0] = channelShown(0);
    plotControls_.enabled[1] = channelShown(1);
    auto &mode = plotControls_.options.mode;
    mode = mode == plot::Mode::Spectrum ? plot::Mode::SpectrumOverlay : mode == plot::Mode::SpectrumOverlay ? plot::Mode::Time : plot::Mode::Spectrum;
    plotControls_.options.spectrum.channel = plotControls_.options.cursors.channel = selectedChannel_;
    if (applyDisplay(plot::Controls::Count, now)) closePanel();
}
} // namespace openosc
