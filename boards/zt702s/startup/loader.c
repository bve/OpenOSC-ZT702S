// Installs parts 2 and 3 of the image. They come in the update file itself, behind the part the factory bootloader
// installs: it reads no further than the length in the file's header and then deletes the file. Deleting leaves the
// data on the SPI flash, so the loader looks for the tail's blocks on the whole chip, wherever the file system had put
// them. Each block names its build and its place; the whole is checked against the CRC built into part 1. Then it is
// written to the MCU's flash bank 2: part 2 between 0x08081000 and 0x080C0000, part 3 between 0x080D2000 and 0x080FF000.
//
// It never touches anything else: bank 1 (this code, written by the bootloader) stays locked, and every erase
// and program address is checked against these two windows. Between them lies the factory bootloader
// (0x080C0000), above them the settings and the calibration (0x080FF000).
// The flash sequence is the bootloader's own (its routines at 0x080C4364, 0x080C44AC, 0x080C459C).
#include "loader.h"
#include <string.h>
#include "board.h"
#include "lcd.h"
#include "sflash.h"

#define PART2_FLOOR 0x08081000u
#define PART2_CEIL  0x080C0000u
#define PART3_FLOOR 0x080D2000u
#define PART3_CEIL  0x080FF000u
#define SECTOR 2048u

extern const uint8_t _part2_start[], _part2_end[], _part3_start[], _part3_end[];
__attribute__((section(".part2_info"), used))
const volatile part2_info_t part2_info = {PART2_MAGIC, (uint32_t)_part2_start, (uint32_t)_part2_end, (uint32_t)_part3_start, (uint32_t)_part3_end, 0};

uint32_t crc32_update(uint32_t crc, const uint8_t *p, uint32_t n) {
    static const uint32_t t[16] = {0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
                                   0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        crc = t[crc & 15] ^ (crc >> 4);
        crc = t[crc & 15] ^ (crc >> 4);
    }
    return ~crc;
}

/* Whether n bytes from addr on lie wholly in one of the two windows. */
static int writable(uint32_t addr, uint32_t n) {
    return (addr >= PART2_FLOOR && addr < PART2_CEIL && n <= PART2_CEIL - addr)
        || (addr >= PART3_FLOOR && addr < PART3_CEIL && n <= PART3_CEIL - addr);
}

static int part2_ok(void) {
    uint32_t start = part2_info.start, end = part2_info.end, start3 = part2_info.start3, end3 = part2_info.end3;
    if (part2_info.magic != PART2_MAGIC || start != PART2_FLOOR || end < start || end > PART2_CEIL
        || start3 != PART3_FLOOR || end3 < start3 || end3 > PART3_CEIL) return 0;
    return crc32_update(crc32_update(0, (const uint8_t *)start, end - start), (const uint8_t *)start3, end3 - start3) == part2_info.crc;
}

/* ---- flash bank 2 ---- */
#define FL(o) REG32(0x40022000u + (o))
#define FL_UNLOCK2 0x44
#define FL_STS2    0x4C
#define FL_CTRL2   0x50
#define FL_ADDR2   0x54

static int fl_wait(void) {
    for (uint32_t n = 0; n < 8000000; n++) {
        uint32_t s = FL(FL_STS2);
        if (s & 1) continue;                    /* busy */
        FL(FL_STS2) = 0x34;                     /* clear the error and done flags */
        return s & 0x14 ? -1 : 0;               /* program error, erase/program protection error */
    }
    return -2;
}

static int fl_erase(uint32_t addr) {
    if (!writable(addr, SECTOR) || addr % SECTOR) return -3;
    FL(FL_CTRL2) |= 2;
    FL(FL_ADDR2) = addr;
    FL(FL_CTRL2) |= 0x40;
    int r = fl_wait();
    FL(FL_CTRL2) &= ~2u;
    return r;
}

static int fl_program(uint32_t addr, const uint8_t *p, uint32_t n) {
    if (!writable(addr, n)) return -3;
    int r = 0;
    FL(FL_CTRL2) |= 1;
    for (uint32_t i = 0; i < n && !r; i++) {
        if (p[i] == 0xFF) continue;
        *(volatile uint8_t *)(addr + i) = p[i];
        r = fl_wait();
    }
    FL(FL_CTRL2) &= ~1u;
    return r;
}

/* ---- the blocks on the SPI flash ---- */
#define CHIP_BYTES (16u << 20)
extern uint8_t loader_memory[];         /* the application's own working memory, not yet in use (Scratch) */
#define block ((part2_block_t *)loader_memory)
#define place ((uint16_t *)(loader_memory + sizeof(part2_block_t)))     /* of each block: address / 512 */

static uint32_t part2_bytes(void) { return part2_info.end - part2_info.start; }
static uint32_t image_bytes(void) { return part2_bytes() + part2_info.end3 - part2_info.start3; }
static int row = 2;

static void say(const char *s, uint16_t fg) { lcd_text(1, row++, s, fg, C_BLACK); }

static void progress(uint32_t done, uint32_t total) { lcd_fill(20, 200, (uint16_t)(done * 280 / total), 8, C_GREEN); }

/* Every block of this build: 1 when none is missing. */
static int find_blocks(uint32_t count) {
    uint32_t found = 0;
    for (uint32_t i = 0; i < count; i++) place[i] = 0xFFFF;
    for (uint32_t a = 0; a < CHIP_BYTES && found < count; a += 512) {
        sflash_read(a, (uint8_t *)block, 12);
        WDT_CMD = 0xAAAA;
        if (block->magic != BLOCK_MAGIC || block->crc != part2_info.crc || block->count != count || block->index >= count) continue;
        if (place[block->index] == 0xFFFF) found++;
        place[block->index] = (uint16_t)(a / 512);
    }
    return found == count;
}

/* The bytes from offset on, of block i. */
static uint32_t read_block(uint32_t i) {
    uint32_t left = image_bytes() - i * BLOCK_DATA;
    sflash_read(place[i] * 512u, (uint8_t *)block, 512);
    WDT_CMD = 0xAAAA;
    return left < BLOCK_DATA ? left : BLOCK_DATA;
}

static int install(void) {
    uint32_t count = (image_bytes() + BLOCK_DATA - 1) / BLOCK_DATA, crc = 0;
    sflash_init();
    if (!find_blocks(count)) { say("the rest of the firmware is not there", C_RED); return -1; }
    for (uint32_t i = 0; i < count; i++) { uint32_t n = read_block(i); crc = crc32_update(crc, block->data, n); }
    if (crc != part2_info.crc) { say("the update file is damaged", C_RED); return -1; }
    say("installing ...", C_WHITE);
    lcd_fill(19, 199, 282, 10, C_GRAY);
    lcd_fill(20, 200, 280, 8, C_BLACK);
    FL(FL_UNLOCK2) = 0x45670123;
    FL(FL_UNLOCK2) = 0xCDEF89AB;
    FL(FL_STS2) = 0x34;
    int r = 0;
    for (uint32_t a = part2_info.start; a < part2_info.end && !r; a += SECTOR) { r = fl_erase(a); WDT_CMD = 0xAAAA; }
    for (uint32_t a = part2_info.start3; a < part2_info.end3 && !r; a += SECTOR) { r = fl_erase(a); WDT_CMD = 0xAAAA; }
    for (uint32_t i = 0; i < count && !r; i++) {
        uint32_t n = read_block(i), offset = i * BLOCK_DATA, first = part2_bytes();
        uint32_t m = offset >= first ? 0 : n < first - offset ? n : first - offset;    /* of part 2 */
        if (m) r = fl_program(part2_info.start + offset, block->data, m);
        if (!r && n > m) r = fl_program(part2_info.start3 + offset + m - first, block->data + m, n - m);
        progress(i + 1, count);
    }
    FL(FL_CTRL2) |= 0x80;                       /* lock bank 2 again */
    if (r || !part2_ok()) { say("writing failed", C_RED); return -2; }
    return 0;
}

void loader_run(void) {
    if (part2_ok()) return;
    keys_init();
    lcd_init();
    GPIO_SCR(GPIOB) = 1u << 11;                 /* stock: PB11 high once the display is set up */
    lcd_fill(0, 0, LCD_W, LCD_H, C_BLACK);
    backlight(1);
    lcd_text(1, 0, "OpenOSC for the ZT-702S / XE-702S", C_CYAN, C_BLACK);
    if (!install()) {
        say("done", C_GREEN);                    /* no reset: one lets go of the power hold and the device goes off */
        delay_ms(300);
        return;
    }
    row++;
    say("Copy the .ZTK file into the folder", C_WHITE);
    say("firmware of the DISK drive again.", C_WHITE);
    row++;
    say("F1: show the DISK drive over USB", C_YELLOW);
    say("hold POWER: off", C_YELLOW);
    uint32_t seen_up = 0, power_since = 0;
    for (;;) {
        WDT_CMD = 0xAAAA;
        delay_ms(10);
        uint32_t k = keys_read();
        seen_up |= ~k;
        k &= seen_up;
        if (k & 1) to_bootloader();
        if (k & (1u << KEY_POWER)) { if (!power_since) power_since = millis() | 1; else if (millis() - power_since > 1200) shut_down(" switching off                          "); }
        else power_since = 0;
    }
}
