#include "openosc/storage/nor_flash.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/platform/cooperative_service.hpp"
#include "ff.h"
#include <cstring>
extern "C" {
#include "sflash.h"
}

namespace openosc {
bool NorFlash::initialize() {
    sflash_init();
    geometry_.jedecId = sflash_id();
    const uint8_t device = uint8_t(geometry_.jedecId);      // 0x90: capacity code less one (0x17 = 16 MiB)
    if (!geometry_.jedecId || geometry_.jedecId == 0xffff || device < 0x13 || device > 0x17) return fail("NOR NOT FOUND");
    geometry_.capacity = 1U << (device + 1);
    error_ = "";
    return true;
}
bool NorFlash::ready(uint32_t timeoutMs) {
    const uint32_t start = Board::milliseconds();
    do {
        if (!(sflash_status() & 1)) return true;
        Board::service();
        CooperativeService::poll(Board::milliseconds());
    } while (Board::milliseconds() - start < timeoutMs);
    return fail("NOR BUSY TIMEOUT");
}
bool NorFlash::read(uint32_t address, void* data, size_t size) {
    if (address > geometry_.capacity || size > geometry_.capacity - address || (!data && size)) return fail("NOR READ OUT OF RANGE");
    if (!size) return true;
    if (!ready()) return false;
    sflash_read(address, static_cast<uint8_t*>(data), size);
    return true;
}
bool NorFlash::matches(uint32_t address, const uint8_t* data, uint32_t size, bool& identical) {
    uint8_t verify[256];
    identical = false;
    while (size) {
        const uint32_t chunk = size < sizeof verify ? size : sizeof verify;
        if (!read(address, verify, chunk)) return false;
        if (std::memcmp(verify, data, chunk)) return true;
        address += chunk; data += chunk; size -= chunk;
    }
    identical = true;
    return true;
}
bool NorFlash::eraseSector(uint32_t address) {
    if ((address & 4095) || address >= geometry_.capacity || geometry_.capacity - address < 4096) return fail("NOR ERASE OUT OF RANGE");
    if (!ready() || sflash_erase4k(address)) return fail("NOR ERASE FAILED");
    return true;
}
bool NorFlash::programPage(uint32_t address, const uint8_t* data, uint16_t size) {
    if ((address & 255) + size > 256 || address >= geometry_.capacity || geometry_.capacity - address < size || !data || !size)
        return fail("NOR PROGRAM OUT OF RANGE");
    bool identical;
    if (!ready() || sflash_program(address, data, size)) return fail("NOR PROGRAM FAILED");
    if (!matches(address, data, size, identical)) return false;
    return identical || fail("NOR WRITE VERIFY FAILED");
}
bool NorFlash::writeSector(uint32_t address, const uint8_t* data, bool forceErase) {
    if ((address & 4095) || address >= geometry_.capacity || geometry_.capacity - address < 4096 || !data)
        return fail("NOR WRITE OUT OF RANGE");
    if (!forceErase) {
        bool identical;
        if (!matches(address, data, 4096, identical)) return false;
        if (identical) return true;
    }
    if (!eraseSector(address)) return false;
    for (unsigned offset = 0; offset < 4096; offset += 256) {
        bool erased = true;
        for (unsigned i = 0; i < 256 && erased; ++i) erased = data[offset + i] == 0xff;
        bool identical;
        if (!erased) { if (!programPage(address + offset, data + offset, 256)) return false; }
        else if (!matches(address + offset, data + offset, 256, identical)) return false;
        else if (!identical) return fail("NOR ERASE VERIFY FAILED");
        Board::service();
        CooperativeService::poll(Board::milliseconds());
    }
    return true;
}
}
