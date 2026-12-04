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
bool NorFlash::writeSector(uint32_t address, const uint8_t* data) {
    if ((address & 4095) || address >= geometry_.capacity || geometry_.capacity - address < 4096 || !data)
        return fail("NOR WRITE OUT OF RANGE");
    uint8_t verify[256];
    bool identical = true;
    for (unsigned offset = 0; offset < 4096 && identical; offset += 256) {
        if (!read(address + offset, verify, sizeof verify)) return false;
        identical = !std::memcmp(verify, data + offset, sizeof verify);
    }
    if (identical) return true;
    if (!ready() || sflash_erase4k(address)) return fail("NOR ERASE FAILED");
    for (unsigned offset = 0; offset < 4096; offset += 256) {
        bool erased = true;
        for (unsigned i = 0; i < 256 && erased; ++i) erased = data[offset + i] == 0xff;
        if (!erased && sflash_program(address + offset, data + offset, 256)) return fail("NOR PROGRAM FAILED");
        if (!read(address + offset, verify, sizeof verify)) return false;
        if (std::memcmp(verify, data + offset, sizeof verify)) return fail("NOR WRITE VERIFY FAILED");
        Board::service();
        CooperativeService::poll(Board::milliseconds());
    }
    return true;
}
}
