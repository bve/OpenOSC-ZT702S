// MMEMory:UPLoad takes OpenOSC's own image files for its Recovery. This board's images are installed by the
// factory bootloader from its USB disk, so every name is refused as unknown.
#include "openosc/application/firmware_upload.hpp"

namespace openosc {
FIL FirmwareUpload::file_{};
void FirmwareUpload::cancel() {}
int FirmwareUpload::write(const void *, const char *, uint32_t, const uint8_t *, size_t) { return -257; }
int FirmwareUpload::end(const void *, uint32_t &, uint32_t &) { return -221; }
int FirmwareUpload::staged(const char *) { return -257; }
} // namespace openosc
