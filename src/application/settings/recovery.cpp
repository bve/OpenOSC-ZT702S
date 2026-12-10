#include "openosc/application/controller.hpp"
#if defined(__arm__)
#include "openosc/companion/file_storage.hpp"
#endif
#include "openosc/platform/recovery_request.hpp"
#include "openosc/storage/layout.hpp"
#include <cstdio>

namespace openosc {
void ApplicationController::recoveryFromSettings(uint32_t) {
    if (recoveryPending_ || shutdownSequence_.active()) return; // Keep an accepted SCPI request through the handoff.
#if OPENOSC_BOARD == 702
    if (offerUpdate()) return;
#endif
    recoveryInstall_[0] = 0;
    confirmShutdown(ShutdownAction::Recovery);
}
#if OPENOSC_BOARD == 702
// ZT702S: an update in /openosc/UPDATE goes to the factory bootloader, whose own screen only says "Press F2 to EXIT".
bool ApplicationController::offerUpdate() {
    static char notice[FF_MAX_LFN + 120];
    char name[FF_MAX_LFN + 1];
    if (!RecoveryRequest::update(name, sizeof name)) return false;
    std::snprintf(notice, sizeof notice, "%s. Next, the bootloader's screen opens: press F2 there to install it. Do not switch off.", name);
    recoveryInstall_[0] = 0;
    confirmAction_ = ShutdownAction::Recovery;
    confirmOperation(ui::Confirmation("INSTALL UPDATE?", "Install", notice), &ApplicationController::requestShutdown);
    updateOffered_ = true;
    return true;
}
void ApplicationController::dropUpdate() {
    char name[FF_MAX_LFN + 1], path[FF_MAX_LFN + 20];
    if (RecoveryRequest::update(name, sizeof name) && size_t(std::snprintf(path, sizeof path, "%s/%s", storage::Layout::Update, name)) < sizeof path)
        f_unlink(path);
}
#elif defined(__arm__)
// ZT703S/ZT706S: OpenOSC's Recovery installs the image from /openosc/UPDATE by name and starts it.
bool ApplicationController::offerUpdate() {
    static char notice[sizeof companion::uploadedName + 64];
    const char *name = companion::uploadedName;
    if (!*name || !RecoveryRequest::installSupported() || !fs_.mounted() || upload_.staged(name)) return false;
    std::snprintf(notice, sizeof notice, "%s. Recovery installs it and restarts. Do not switch off.", name);
    std::snprintf(recoveryInstall_, sizeof recoveryInstall_, "%s", name);
    confirmAction_ = ShutdownAction::Recovery;
    confirmOperation(ui::Confirmation("INSTALL UPDATE?", "Install", notice), &ApplicationController::requestShutdown);
    return true;
}
#endif
void ApplicationController::serviceRecovery(uint32_t now) {
#if defined(__arm__)
    if (companion::uploadedUpdate && !recoveryPending_ && !shutdownSequence_.active()) { companion::uploadedUpdate = false; offerUpdate(); }
#endif
    if (!recoveryPending_ || int32_t(now-recoveryAt_)<0) return;
    recoveryPending_=false;
    confirmAction_=ShutdownAction::Recovery; requestShutdown(now);
}
} // namespace openosc
