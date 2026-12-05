#pragma once
#include <cstddef>
#include <cstdint>

namespace openosc {
struct NorGeometry {
    uint32_t jedecId = 0;
    uint32_t capacity = 0;
    uint16_t pageSize = 256;
    uint16_t eraseSize = 4096;
    bool sfdp = false;
    bool fourByte = false;
};
// The 16 MiB chip on SPI2 (drivers/sflash.c), three address bytes; the factory bootloader's USB disk is its
// FAT volume. Same interface as upstream's.
class NorFlash {
public:
    bool initialize();
    bool read(uint32_t address, void* data, size_t size);
    bool writeSector(uint32_t address, const uint8_t* data, bool forceErase = false);
    bool matches(uint32_t address, const uint8_t* data, uint32_t size, bool& identical);
    bool eraseSector(uint32_t address);
    bool programPage(uint32_t address, const uint8_t* data, uint16_t size);
    bool ready(uint32_t timeoutMs = 5000);
    bool restoreLegacyAddressing() { return true; }
    const NorGeometry& geometry() const { return geometry_; }
    const char* error() const { return error_; }
private:
    bool fail(const char* message) { error_ = message; return false; }
    NorGeometry geometry_;
    const char* error_ = "NOR NOT INITIALIZED";
};
}
