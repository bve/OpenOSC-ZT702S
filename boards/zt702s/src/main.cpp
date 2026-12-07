// The ZT702S's start: upstream's src/application/main.cpp without the second stage's picture, the factory
// image's checksum, the clock choice and its boot guard.
#include "openosc/application/boot_guard.hpp"
#include "openosc/application/boot_timing.hpp"
#include "openosc/application/controller.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/platform/factory_backup.hpp"
#include "openosc/platform/stack_guard.hpp"
#include "openosc/platform/watchdog.hpp"
#include <new>

namespace {
class RunModeSetting final : public openosc::BootGuard::Setting {
public:
    explicit RunModeSetting(openosc::PreferencesFile &file) : file_(file) {}
    bool saveRunMode(uint32_t mode) override {
        auto values = file_.values();
        values.scope.runMode = mode;
        return file_.save(values);
    }
private:
    openosc::PreferencesFile &file_;
};
// Built once in static memory, in this order, and never destroyed: the stack is for the calls.
template <class T> struct Static {
    alignas(T) uint8_t storage[sizeof(T)];
    template <class... Args> T &make(Args &&...args) { return *new (storage) T(static_cast<Args &&>(args)...); }
};
using namespace openosc;
Static<BatteryMonitor> battery_;
Static<McuTemperature> temperature_;
Static<LvglDisplay> display_;
Static<NorFlash> nor_;
Static<BlockDevice> disk_;
Static<Filesystem> fs_;
Static<PreferencesFile> preferences_;
Static<BootGuard> guard_;
Static<ThemeStore> themes_;
Static<ScreenshotWriter> screenshots_;
Static<DataAccess> data_;
Static<ApplicationController> controller_;
} // namespace

extern "C" int main(void) {
    StackGuard::arm();
    auto &display = display_.make();
    display.showBootSplash(false);
    if (!Board::initialize()) Watchdog::fatal(boot_diagnostics.error);
    BootTiming::mark(BootTiming::Start);
    auto &battery = battery_.make();
    battery.initialize();
    auto &temperature = temperature_.make();
    const auto startup = temperature.captureStartup();
    auto &nor = nor_.make();
    auto &disk = disk_.make(nor);
    auto &fs = fs_.make(disk);
    const bool norReady = nor.initialize();
    BootTiming::mark(BootTiming::Nor);
    const bool diskReady = norReady && disk.initialize();
    BootTiming::mark(BootTiming::Disk);
    if (diskReady) fs.mountPrepared(storage::DirectorySet::Application, [] { BootTiming::mark(BootTiming::Fat); });
    boot_diagnostics.flashStatus = fs.result();
    BootTiming::mark(BootTiming::Mounted);
    Watchdog::progress();
    zt702s::backupFactoryData(fs); // Once; later boots only see the files are there. USB is not up yet.
    auto &preferences = preferences_.make(fs);
    preferences.load();
    BootTiming::mark(BootTiming::Settings);
    Watchdog::progress();
    auto &guard = guard_.make(fs);
    RunModeSetting setting(preferences);
    const auto start = guard.start(preferences.values().scope.runMode, setting);
    auto &themes = themes_.make(fs);
    auto &screenshots = screenshots_.make(fs);
    auto &data = data_.make(fs);
    data.meter().startupJunction(startup);
    auto &controller = controller_.make(display, nor, fs, preferences, themes, screenshots, data, battery, temperature);
    controller.bootGuard(guard, start);
    controller.run();
}
