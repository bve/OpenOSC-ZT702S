#pragma once
#include <cstdint>

// An application staged by the running one at the end of its own slot, for Recovery to install:
// the deflate below the last sector, this record in it.
namespace openosc::companion::ota {
struct Staged {
    uint32_t magic, offset, packed, application, crc, check;
};
inline constexpr uint32_t StagedMagic = 0x4753534F; // "OSSG"
inline uint32_t stagedCheck(const Staged &s) { return ~(s.magic ^ s.offset ^ s.packed ^ s.application ^ s.crc); }
// Recovery: install a staged application into the slot. False: nothing staged, or it failed.
bool installStaged();
}
