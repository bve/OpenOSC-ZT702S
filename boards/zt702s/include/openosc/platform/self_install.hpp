#pragma once
#include <cstdint>

// ZT702S: an update installed by OpenOSC itself, so that it needs no F2 on the factory bootloader's screen (which
// installs what lies in /firmware only once its USB disk is left with F2 or written over USB).
namespace openosc::self_install {
// The .ZTK's last 512 bytes (build.py): this magic, then part 1's CRC32 and length.
constexpr uint32_t CheckMagic = 0x3150534F; // "OSP1"
// Before the volume goes: part 1 of /openosc/UPDATE/<name> decrypted into one file and checked against that CRC,
// then the update and that file deleted (their data stays on the SPI flash). Unchecked (no CRC block, an older
// build or the stock file) and Broken change nothing.
enum class Prepared : uint8_t { Ready, Unchecked, Broken };
Prepared prepare(const char *name);
bool prepared();
// After the volume went, from part 2: part 1 written from that data, the vector table last, then started in place.
// Its loader installs parts 2 and 3 from the update's tail, as after the bootloader.
[[noreturn]] void run();
} // namespace openosc::self_install
