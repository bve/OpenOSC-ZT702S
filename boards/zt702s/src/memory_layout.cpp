#include "openosc/application/memory_layout.hpp"
#include <cstdint>

// boards/zt702s/link.ld: the end of .bss, the stack's top, and where each of the image's three parts ends.
extern "C" const uint8_t end[], _estack[], _part1_end[], _part2_end[], _part3_end[];

namespace openosc {
namespace {
uint32_t address(const uint8_t *symbol) { return uint32_t(reinterpret_cast<uintptr_t>(symbol)); }
}

// The AT32F403A's 224 KiB of RAM (EOPB0 = 0x00): .data and .bss with LVGL's pool from its start, then
// newlib's small heap and the main stack up to the bootloader's hand-over words in the top 256 bytes.
// Flash: the image's three parts, each up to the next stock area (boards/zt702s/link.ld).
void MemoryLayout::read(MemoryReport &report) {
    report.count = 0;
    report.heapBank = "RAM";
    MemoryRegion region;
    if (MemoryRegion::of(region, "RAM", 0x20000000, 224U << 10, 0x20000000, address(end), address(_estack), true))
        report.add(region);
    struct Part { const char *name; uint32_t start, bytes; const uint8_t *end; };
    static constexpr Part parts[] = {
        {"Flash 1", 0x08001000, 512U << 10, _part1_end},
        {"Flash 2", 0x08081000, 0x080C0000 - 0x08081000, _part2_end},
        {"Flash 3", 0x080D2000, 0x080FF000 - 0x080D2000, _part3_end},
    };
    for (const auto &part : parts)
        if (MemoryRegion::of(region, part.name, part.start, part.bytes, part.start, address(part.end), part.start + part.bytes))
            report.add(region);
}
} // namespace openosc
