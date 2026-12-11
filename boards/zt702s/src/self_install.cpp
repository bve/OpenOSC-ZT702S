#include "openosc/platform/self_install.hpp"
#include "openosc/platform/scratch.hpp"
#include "openosc/platform/watchdog.hpp"
#include "openosc/platform/ztk_cipher.hpp"
#include "openosc/storage/file_extents.hpp"
#include "openosc/storage/layout.hpp"
#include "ff.h"
#include <cstdio>
#include <cstring>
#include <new>
extern "C" {
#include "board.h"
uint32_t crc32_update(uint32_t crc, const uint8_t *p, uint32_t n); // startup/loader.c
}

namespace openosc::self_install {
namespace {
constexpr uint8_t Key[8] = {'Z', 'X', '7', '9', 'A', 'E', 'D', 'K'};
// Bank 1 above the first 4 KiB, which stay the bootloader's, and bank 2's first 4 KiB: the 512 KiB the bootloader and
// build.py allow for part 1 (part 2 starts at 0x08081000).
constexpr uint32_t Base = 0x08001000, Limit = 0x08081000, Bank2 = 0x08080000;
constexpr uint32_t Page = 2048, Chunk = 4096;
constexpr char Plain[] = "/openosc/UPDATE/PART1.BIN";
struct Run { uint32_t address, bytes; };
struct Plan {
    uint32_t bytes = 0, crc = 0, runs = 0;
    Run run[FileExtents::MaxRuns];
} plan;
bool ready = false;

uint32_t word(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }

// Decrypts part 1 into Plain and maps it: false when any step fails, the file then deleted.
bool decrypt(FIL &in, uint32_t bytes, uint32_t crc) {
    auto *cipher = new (Scratch::memory()) ztk::Cipher(Key);
    uint8_t *buffer = Scratch::memory() + sizeof(ztk::Cipher) + (-sizeof(ztk::Cipher) & 7);
    FIL out;
    if (f_open(&out, Plain, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return false;
    bool ok = f_expand(&out, bytes, 1) != FR_INT_ERR && f_lseek(&in, 16) == FR_OK; // Else allocated as it is written.
    uint32_t sum = 0;
    for (uint32_t done = 0; ok && done < bytes; done += Chunk) {
        UINT count = 0, written = 0;
        ok = f_read(&in, buffer, Chunk, &count) == FR_OK && count == Chunk; // Whole pages: build.py.
        for (uint32_t i = 0; ok && i < Chunk; i += 8) cipher->decrypt(buffer + i, buffer + i);
        // The stack in the RAM, the reset vector in part 1.
        if (ok && !done) ok = word(buffer) - 0x20000001u < 0x38000u && word(buffer + 4) - Base < bytes;
        sum = crc32_update(sum, buffer, Chunk);
        ok = ok && f_write(&out, buffer, Chunk, &written) == FR_OK && written == Chunk;
        Watchdog::progress();
    }
    ok = f_close(&out) == FR_OK && ok && sum == crc;
    FileExtents extents;
    if (ok && f_open(&out, Plain, FA_READ) == FR_OK) {
        ok = extents.map(out) == FileExtents::Result::Mapped;
        f_close(&out);
        plan.runs = 0;
        for (uint32_t offset = 0, address, length; ok && offset < bytes; offset += length) {
            ok = plan.runs < FileExtents::MaxRuns && extents.locate(offset, address, length) && length;
            if (length > bytes - offset) length = bytes - offset;
            if (ok) plan.run[plan.runs++] = {address, length};
        }
    } else ok = false;
    if (!ok) f_unlink(Plain);
    return ok;
}
} // namespace

Prepared prepare(const char *name) {
    ready = false;
    char path[FF_MAX_LFN + 20];
    FIL in;
    if (size_t(std::snprintf(path, sizeof path, "%s/%s", storage::Layout::Update, name)) >= sizeof path ||
        f_open(&in, path, FA_READ) != FR_OK) return Prepared::Unchecked;
    uint8_t head[16], check[12];
    UINT count = 0, tail = 0;
    const FSIZE_t size = f_size(&in);
    bool ok = f_read(&in, head, sizeof head, &count) == FR_OK && count == sizeof head && !std::memcmp(head + 8, Key, 8) &&
              f_lseek(&in, size - 512) == FR_OK && f_read(&in, check, sizeof check, &tail) == FR_OK && tail == sizeof check;
    const uint32_t bytes = word(head);
    // An older build has no CRC block: the bootloader's way. One cut short within part 1 is no update at all.
    if (ok && word(check) != CheckMagic && size >= 16 + FSIZE_t(bytes)) { f_close(&in); return Prepared::Unchecked; }
    ok = ok && word(check) == CheckMagic && word(check + 8) == bytes && bytes && bytes % Chunk == 0 && bytes <= Limit - Base &&
         size >= 16 + bytes + 512;
    Scratch::enter(Scratch::Owner::Update);
    ok = ok && decrypt(in, bytes, word(check + 4));
    f_close(&in);
    if (!ok) return Prepared::Broken;
    plan.bytes = bytes;
    plan.crc = word(check + 4);
    // Their data stays where it is (no TRIM), and nothing is written before run(): the loader too finds the tail so.
    f_unlink(Plain);
    f_unlink(path);
    ready = true;
    return Prepared::Ready;
}
bool prepared() { return ready; }

// From here on nothing may run from bank 1, which is erased: these functions lie in part 2 (link.ld, .selfinstall)
// and call nothing else; the compiler must not make library calls of their loops either (checked in osc.map).
#define BANK2 __attribute__((section(".selfinstall"), noinline))
#define FL(o) REG32(0x40022000u + (o)) // Bank 1: UNLOCK 0x04, STS 0x0C, CTRL 0x10, ADDR 0x14; bank 2 the same at +0x40 (loader.c).
#define SPI2_STS REG32(0x40003808)
#define SPI2_DT REG32(0x4000380C)
namespace {
BANK2 void gap() { for (volatile uint32_t i = 128; i; i--) {} }
BANK2 uint8_t xfer(uint8_t b) {
    SPI2_DT = b;
    for (uint32_t i = 0; i < 200000 && !(SPI2_STS & 1); i++) {}
    const uint8_t r = uint8_t(SPI2_DT);
    for (uint32_t i = 0; i < 200000 && (SPI2_STS & 0x80); i++) {}
    return r;
}
// n bytes from offset of the plain image, read from the SPI flash (sflash.c, its read command).
BANK2 void read(uint32_t offset, volatile uint8_t *to, uint32_t n) {
    for (uint32_t r = 0, start = 0; r < plan.runs && n; start += plan.run[r++].bytes) {
        if (offset >= start + plan.run[r].bytes) continue;
        uint32_t address = plan.run[r].address + (offset - start), k = start + plan.run[r].bytes - offset;
        if (k > n) k = n;
        GPIO_CLR(GPIOB) = 1u << 12; gap();
        xfer(0x03); xfer(uint8_t(address >> 16)); xfer(uint8_t(address >> 8)); xfer(uint8_t(address));
        for (uint32_t i = 0; i < k; i++) *to++ = xfer(0xA5);
        gap(); GPIO_SCR(GPIOB) = 1u << 12; gap();
        offset += k; n -= k;
    }
}
BANK2 uint32_t crc32(uint32_t crc, const volatile uint8_t *p, uint32_t n) {
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        for (unsigned k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}
BANK2 uint32_t bank(uint32_t address) { return address >= Bank2 ? 0x40 : 0; } // Its registers' offset.
BANK2 int wait(uint32_t b) {
    for (uint32_t n = 0; n < 8000000; n++) {
        const uint32_t s = FL(0x0C + b);
        if (s & 1) continue;
        FL(0x0C + b) = 0x34;
        return s & 0x14 ? -1 : 0;
    }
    return -2;
}
BANK2 int erase(uint32_t address) {
    const uint32_t b = bank(address);
    FL(0x10 + b) |= 2; FL(0x14 + b) = address; FL(0x10 + b) |= 0x40;
    const int r = wait(b);
    FL(0x10 + b) &= ~2u;
    return r;
}
// One 2 KiB page of part 1, from its data: erased, programmed and compared.
BANK2 int write(uint32_t offset, volatile uint8_t *data) {
    const uint32_t address = Base + offset;
    if (address < Base || address + Page > Limit) return -3;
    read(offset, data, Page);
    const uint32_t b = bank(address);
    int r = erase(address);
    FL(0x10 + b) |= 1;
    for (uint32_t i = 0; i < Page && !r; i++) {
        if (data[i] == 0xFF) continue;
        *(volatile uint8_t *)(address + i) = data[i];
        r = wait(b);
    }
    FL(0x10 + b) &= ~1u;
    for (uint32_t i = 0; i < Page && !r; i++) if (*(volatile uint8_t *)(address + i) != data[i]) r = -4;
    WDT_CMD = 0xAAAA;
    return r;
}
// Into the application at 0x08001000 as the bootloader enters it, with no reset: a reset lets go of the power hold
// (PC14) and the device goes off. Its start-up sets the clocks again; nothing may still write the RAM it clears.
[[noreturn]] BANK2 void start() {
    for (uint32_t i = 0; i < 8; i++) { REG32(0xE000E180 + 4 * i) = 0xFFFFFFFF; REG32(0xE000E280 + 4 * i) = 0xFFFFFFFF; }
    REG32(0xE000E010) = 0; // SysTick
    for (uint32_t c = 0; c < 7; c++) { REG32(0x40020008 + 0x14 * c) &= ~1u; REG32(0x40020408 + 0x14 * c) &= ~1u; } // DMA1, DMA2
    REG32(0xE000ED08) = Base; // VTOR
    const uint32_t sp = REG32(Base), pc = REG32(Base + 4);
    __asm volatile("msr msp, %0\n cpsie i\n bx %1" ::"r"(sp), "r"(pc) : "memory");
    __builtin_unreachable();
}
} // namespace

[[noreturn]] BANK2 void run() {
    __asm volatile("cpsid i" ::: "memory");
    volatile uint8_t *page = loader_memory;
    // The data as checked before the volume went: else nothing is written.
    uint32_t crc = 0;
    for (uint32_t offset = 0; offset < plan.bytes; offset += Page) {
        read(offset, page, Page);
        crc = crc32(crc, page, Page);
        WDT_CMD = 0xAAAA;
    }
    int r = 0;
    if (crc == plan.crc) { // Else the application as it is.
        FL(0x04) = 0x45670123; FL(0x04) = 0xCDEF89AB;
        FL(0x44) = 0x45670123; FL(0x44) = 0xCDEF89AB; // Bank 2 for part 1's last 4 KiB.
        FL(0x0C) = 0x34; FL(0x4C) = 0x34;
        // The vector table's page erased first and written last: cut short, the bootloader finds no application
        // to start, where the old table would run into the new code.
        r = erase(Base);
        for (uint32_t offset = Page; offset < plan.bytes && !r; offset += Page) r = write(offset, page);
        // The whole of it as written, page 0's data first: a page misread from the SPI flash was written as read.
        if (!r) {
            read(0, page, Page);
            if (crc32(crc32(0, page, Page), (const volatile uint8_t *)(Base + Page), plan.bytes - Page) != plan.crc) r = -5;
        }
        if (!r) r = write(0, page);
        FL(0x10) |= 0x80; FL(0x50) |= 0x80; // Locked again.
    }
    if (!r) start(); // The new part 1: its loader installs parts 2 and 3.
    REG32(0xE000ED0C) = (REG32(0xE000ED0C) & 0x700) | 0x05FA0004; // Part 1 broken: off; F1 and the power key, its USB disk.
    for (;;) {}
}
} // namespace openosc::self_install
