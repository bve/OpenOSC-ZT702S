// The factory regions of the internal flash, saved to the disk once (factory_backup.hpp). The same
// idea as Recovery's FactoryBackup on the ZT703S, which this device cannot run: written by the
// application at boot instead, silently, with a temporary file, a readback check and a rename.
#include "openosc/platform/factory_backup.hpp"
#include "openosc/platform/watchdog.hpp"
#include "openosc/storage/directories.hpp"
#include "openosc/storage/filesystem.hpp"
#include "openosc/storage/layout.hpp"
#include "openosc/update/crc32.hpp"
#include <cstdio>
#include <cstring>

namespace openosc::zt702s {
namespace {
struct Region {
    const char *path;
    uint32_t base, bytes;
    const char *what;
};
// HARDWARE.md, "Internal flash": everything an update never writes. The calibration page is the one
// piece that exists nowhere outside this device.
constexpr Region Regions[] = {
    {"/openosc/BACKUP/FACTORY_BOOT_08000000.bin", 0x08000000, 0x1000, "factory bootloader vector table"},
    {"/openosc/BACKUP/FACTORY_BOOT_080C0000.bin", 0x080c0000, 0x12000, "factory bootloader code, pictures, fonts"},
    {"/openosc/BACKUP/FACTORY_SETTINGS_080FF000.bin", 0x080ff000, 0x800, "stock settings page"},
    {"/openosc/BACKUP/FACTORY_CALIB_080FF800.bin", 0x080ff800, 0x800, "factory configuration and calibration page"},
};
constexpr const char *Temporary = "/openosc/BACKUP/FACTORY_702S.tmp";
constexpr const char *Metadata = "/openosc/BACKUP/FACTORY_702S.txt";
constexpr uint32_t Chunk = 512; // Writes go from the memory-mapped flash; this buffers the readback.

bool present(const Region &region) {
    FILINFO info{};
    return f_stat(region.path, &info) == FR_OK && info.fsize == region.bytes;
}

bool copy(const Region &region) {
    FIL file{};
    if (f_open(&file, Temporary, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    bool success = true;
    for (uint32_t offset = 0; success && offset < region.bytes; offset += Chunk) {
        UINT count = 0;
        success = f_write(&file, reinterpret_cast<const void *>(region.base + offset), Chunk, &count) == FR_OK &&
                  count == Chunk;
        Watchdog::progress();
    }
    if (success) success = f_sync(&file) == FR_OK;
    if (f_close(&file) != FR_OK) success = false;
    return success;
}

bool verify(const Region &region) {
    FIL file{};
    if (f_open(&file, Temporary, FA_READ) != FR_OK) return false;
    bool success = f_size(&file) == region.bytes;
    uint8_t buffer[Chunk];
    for (uint32_t offset = 0; success && offset < region.bytes; offset += Chunk) {
        UINT count = 0;
        success = f_read(&file, buffer, Chunk, &count) == FR_OK && count == Chunk &&
                  std::memcmp(buffer, reinterpret_cast<const void *>(region.base + offset), Chunk) == 0;
        Watchdog::progress();
    }
    if (f_close(&file) != FR_OK) success = false;
    return success;
}

bool commit(const Region &region) {
    FILINFO info{};
    if (f_stat(region.path, &info) == FR_OK && f_unlink(region.path) != FR_OK) return false;
    return f_rename(Temporary, region.path) == FR_OK;
}

bool describe() {
    FIL file{};
    if (f_open(&file, Metadata, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    char line[320];
    const auto *uid = reinterpret_cast<const volatile uint32_t *>(0x1ffff7e8); // The chip's 96-bit UID.
    int length = std::snprintf(line, sizeof line,
                               "ZT-702S factory flash backup, made by OpenOSC at its first start.\r\n"
                               "MCU AT32F403AVGT7, UID %08lx%08lx%08lx. The flash cannot be read over\r\n"
                               "SWD (FAP = 1) and unprotecting erases it: these files are the only copy.\r\n"
                               "To restore after such an erase, program each file at its address.\r\n\r\n",
                               static_cast<unsigned long>(uid[2]), static_cast<unsigned long>(uid[1]),
                               static_cast<unsigned long>(uid[0]));
    bool success = length > 0 && static_cast<size_t>(length) < sizeof line;
    for (const auto &region : Regions) {
        UINT count = 0;
        if (success) success = f_write(&file, line, length, &count) == FR_OK && count == UINT(length);
        length = std::snprintf(line, sizeof line, "%s: 0x%08lx, %lu bytes, CRC32 %08lx - %s\r\n",
                               std::strrchr(region.path, '/') + 1, static_cast<unsigned long>(region.base),
                               static_cast<unsigned long>(region.bytes),
                               static_cast<unsigned long>(
                                   Crc32::compute(reinterpret_cast<const void *>(region.base), region.bytes)),
                               region.what);
        success = success && length > 0 && static_cast<size_t>(length) < sizeof line;
        Watchdog::progress();
    }
    UINT count = 0;
    if (success) success = f_write(&file, line, length, &count) == FR_OK && count == UINT(length);
    if (success) success = f_sync(&file) == FR_OK;
    if (f_close(&file) != FR_OK) success = false;
    return success;
}
} // namespace

bool backupFactoryData(Filesystem &fs) {
    if (!fs.mounted()) return false;
    bool complete = true, changed = false;
    for (const auto &region : Regions) {
        if (present(region)) continue;
        if (storage::ensureDirectory(storage::Layout::Backup) != FR_OK) return false;
        const bool saved = copy(region) && verify(region) && commit(region);
        if (!saved) f_unlink(Temporary);
        complete = complete && saved;
        changed = changed || saved;
    }
    FILINFO info{};
    if (changed || (complete && (f_stat(Metadata, &info) != FR_OK || !info.fsize))) complete = describe() && complete;
    return complete;
}
} // namespace openosc::zt702s
