#pragma once

namespace openosc {
class Filesystem;
namespace zt702s {
// Copies the factory regions the updater never touches - the bootloader's vector table and code and
// the stock settings and calibration pages (HARDWARE.md, "Internal flash") - into /openosc/BACKUP,
// once: a region whose file already exists with the right size is left alone. The flash is read
// protected (FAP = 1), so these files are the only backup a device can get, and the calibration page
// is this device's own. Runs at boot, before USB can reach the disk. Returns true when every
// region's file is on the disk, already or now.
bool backupFactoryData(Filesystem &fs);
} // namespace zt702s
} // namespace openosc
