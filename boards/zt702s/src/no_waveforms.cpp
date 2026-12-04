// The ZT702S's generator is a square alone and it has one input channel: upstream's waveform files, their SCPI commands
// and the two-channel frequency response are not built. Nothing here is reached: the menus do not list it
// (generator_editor.cpp, scope_actions.hpp).
#include "openosc/application/bode_csv_file.hpp"
#include "openosc/application/controller.hpp"
#include "openosc/application/scpi_backend.hpp"
#include "openosc/scpi/engine.hpp"
#include "openosc/ui/components/bode_view.hpp"

namespace openosc {
// ---- frequency response ----
void ApplicationController::openBode(uint32_t) {}
void ApplicationController::startBodeSweep(uint32_t) {}
void ApplicationController::saveBodeCsv(uint32_t) {}
void ApplicationController::bodeKeys(const KeyEvents &, uint32_t, uint32_t) {}
void ApplicationController::serviceBode(uint32_t) {}
void ApplicationController::finishBode(uint32_t, Tooltip, const char *) {}
void ApplicationController::showBode(bool) {}
bool ApplicationController::bodeRunning() const { return false; }
bool ApplicationController::bodeOwns() const { return false; }
bool ApplicationController::bodeRestoring() const { return false; }
void BodeCsvFile::cancel(TextId) {}
void BodeCsvFile::service() {}
BodeCsvFile &bodeCsvFile() { static BodeCsvFile file; return file; }
namespace ui {
void BodeView::create(lv_obj_t *, const Theme &) {}
void BodeView::colors(const Theme &) {}
void BodeView::show(const BodeViewData &) {}
BodeView &bodeView() { static BodeView view; return view; }
} // namespace ui

// ---- waveform files ----
void ApplicationController::beginGeneratorEditor(bool wave) {
    generatorEditor_.begin(data_.generator().settings(), wave, data_.generator().snapshot().timerHz);
}
void ApplicationController::openAwgFiles(uint32_t) {}
void ApplicationController::closeAwgFiles(bool) {}
void ApplicationController::showAwgFiles() {}
void ApplicationController::awgFileKeys(uint32_t, uint32_t) {}
void ApplicationController::loadAwgFile(uint32_t) {}
void ApplicationController::serviceAwgFiles(uint32_t) {}
ui::SoftKeys ApplicationController::awgSoftKeys() const { return {}; }
void AwgFiles::close() {}

// ---- SCPI ----
int16_t ApplicationController::remoteBodeSetup(const char *, const MenuRequest &, uint32_t) { return -241; }
int16_t ApplicationController::remoteBodeAction(const char *, const MenuRequest &, uint32_t) { return -241; }
scpi::BodeReading InstrumentBackend::bodeReading() const { return {}; }
int16_t InstrumentBackend::arbitraryBegin(const void *, uint32_t) { return -241; }
void InstrumentBackend::arbitraryByte(const void *, uint8_t) {}
int16_t InstrumentBackend::arbitraryCommit(const void *) { return -241; }
void InstrumentBackend::arbitraryAbort(const void *) {}
size_t InstrumentBackend::arbitraryRead(uint32_t, uint32_t, uint8_t *, size_t) { return 0; }
namespace scpi {
int16_t Engine::arbitraryBegin(const Command &, uint32_t) { return -241; }
bool Engine::arbitraryCommand(const Command &) { return false; }
} // namespace scpi
} // namespace openosc
