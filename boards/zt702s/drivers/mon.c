// Monitor on the USB serial port: lets the PC read and write memory and registers, call code, watch the
// multimeter link and read the disk chip, so that experiments need no new firmware file.
// Numbers are hex. Accesses to addresses that fault are caught and reported.
#ifndef MON_NAME
#define MON_NAME "osc702 0.3"
#endif
#include "mon.h"
#include "board.h"
#include "lcd.h"
#include "sflash.h"
#include "usbcdc.h"

#define SCB_ICSR REG32(0xE000ED04)
#define SCB_CFSR REG32(0xE000ED28)
#define SCB_HFSR REG32(0xE000ED2C)

uint32_t raw_r8(uint32_t a), raw_r16(uint32_t a), raw_r32(uint32_t a);
void raw_w8(uint32_t a, uint32_t v), raw_w16(uint32_t a, uint32_t v), raw_w32(uint32_t a, uint32_t v);
uint32_t raw_call(uint32_t fn, const uint32_t args[4]);
void raw_call_abort(void);

enum { G_NONE = 0, G_ACCESS, G_CALL };
static volatile uint8_t guard, faulted;
static volatile uint32_t fault_pc, fault_cfsr;
volatile uint32_t mon_call_sp;

/* A fault while the monitor accesses memory for the host: step over the access. While it runs code for
   the host: give the call up. Faults inside an interrupt handler are not the monitor's. */
int mon_fault(uint32_t *frame) {
    uint32_t exc = SCB_ICSR & 0x1FF;
    if (guard == G_NONE || exc < 3 || exc > 6 || (frame[7] & 0x1FF)) return 0;
    uint32_t cfsr = SCB_CFSR;
    SCB_CFSR = cfsr;
    SCB_HFSR = SCB_HFSR;
    fault_pc = frame[6]; fault_cfsr = cfsr;
    faulted = 1;
    if (guard == G_CALL) {
        frame[6] = (uint32_t)raw_call_abort & ~1u;
        frame[7] = 1u << 24;
    } else if (!(cfsr & (1u << 10))) {              /* not an imprecise bus fault: pc is the access */
        uint16_t op = *(const uint16_t *)frame[6];
        frame[6] += (op >> 11) >= 0x1D ? 4 : 2;
    }
    return 1;
}

static int peek(uint32_t a, int size, uint32_t *v) {
    faulted = 0; guard = G_ACCESS;
    *v = size == 1 ? raw_r8(a) : size == 2 ? raw_r16(a) : raw_r32(a);
    guard = G_NONE;
    return !faulted;
}

static int poke(uint32_t a, int size, uint32_t v) {
    faulted = 0; guard = G_ACCESS;
    if (size == 1) raw_w8(a, v); else if (size == 2) raw_w16(a, v); else raw_w32(a, v);
    guard = G_NONE;
    return !faulted;
}

/* ---- output ---- */
static char obuf[192];
static uint32_t olen;
static uint8_t out_dead;                            /* the host stopped reading: drop the rest of this answer */

static void oflush(void) {
    if (olen && !out_dead && usbcdc_write((const uint8_t *)obuf, olen, 300) != olen) out_dead = 1;
    olen = 0;
}
static void oc(char c) { obuf[olen++] = c; if (olen == sizeof obuf) oflush(); }
static void os(const char *s) { while (*s) oc(*s++); }
static void ox(uint32_t v, int digits) { for (int i = digits - 1; i >= 0; i--) oc("0123456789ABCDEF"[(v >> (4 * i)) & 15]); }
static void ou(uint32_t v) {
    char b[10]; int n = 0;
    do { b[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) oc(b[--n]);
}
static void line(const char *s) { os(s); oc('\n'); oflush(); }
static void ok(void) { line("ok"); }
static void fault_line(void) {
    os("err fault pc "); ox(fault_pc, 8); os(" cfsr "); ox(fault_cfsr, 8); oc('\n'); oflush();
}

/* ---- input ---- */
static char *tok(char **p) {
    char *s = *p;
    while (*s == ' ') s++;
    if (!*s) { *p = s; return 0; }
    char *e = s;
    while (*e && *e != ' ') e++;
    if (*e) *e++ = 0;
    *p = e;
    return s;
}
static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c |= 0x20;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}
static int num(const char *s, uint32_t *v) {
    if (!s) return 0;
    if (s[0] == '0' && (s[1] | 0x20) == 'x') s += 2;
    if (!*s) return 0;
    uint32_t r = 0;
    for (int n = 0; *s; s++, n++) {
        int d = hexval(*s);
        if (d < 0 || n >= 8) return 0;
        r = r << 4 | (uint32_t)d;
    }
    *v = r;
    return 1;
}
static int streq(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
/* "0A1B2C" -> bytes, in place. Returns the count, -1 if it is not pairs of hex digits. */
static int hexbytes(char *s, uint8_t **out) {
    uint8_t *d = (uint8_t *)s;
    int n = 0;
    *out = d;
    if (!s) return -1;
    for (; s[0]; s += 2, n++) {
        int h = hexval(s[0]), l = s[1] ? hexval(s[1]) : -1;
        if (h < 0 || l < 0) return -1;
        d[n] = (uint8_t)(h << 4 | l);
    }
    return n;
}

static uint8_t stream;

void mon_frame(uint32_t t_ms, const uint8_t *f, int n, int ok_) {
    if (!stream || !usbcdc_open()) return;
    out_dead = 0;
    os("U "); ou(t_ms); os(ok_ ? " ok " : " bad ");
    for (int i = 0; i < n; i++) ox(f[i], 2);
    oc('\n'); oflush();
}

static const char *const help[] = {
    "i                      chip and state",
    "r <addr> [n]           read n 32-bit words",
    "rb <addr> <n>          read n bytes",
    "w8|w16|w32 <addr> <v>  write",
    "wb <addr> <hexbytes>   write bytes",
    "crc <addr> <n>         CRC32 of n bytes",
    "call <addr> [a0..a3]   call code (thumb), prints r0",
    "g                      GPIO A-E: CFGLR CFGHR IDT ODT",
    "k                      keys (bit i = key i down)",
    "bat                    battery ADC raw",
    "u 0|1                  stream multimeter frames: U <ms> ok|bad <hex>",
    "t <hexbytes>           send to the multimeter chip (USART1)",
    "sfid                   disk chip id and status",
    "sf <addr> <n>          read the disk chip",
    "key <mask> [ms]        hold keys down (bit i = key i), default 100 ms",
    "shot [y0 [y1]]         display rows: P<yy> then <rgb565><count> runs",
    "off | boot | reset     power off, bootloader USB disk, restart",
};

static void run(char *p) {
    char *c = tok(&p);
    uint32_t a = 0, n = 0, v = 0;
    out_dead = 0;
    if (!c) return;
    if (streq(c, "?")) {
        for (unsigned i = 0; i < sizeof help / sizeof help[0]; i++) line(help[i]);
        ok();
    } else if (streq(c, "i")) {
        os(MON_NAME " ms "); ou(millis()); os(" clk "); ou(SystemCoreClock);
        os(" id "); ox(DEBUG_IDCODE, 8); os(" flash "); ou(FLASH_SIZE_KB); os("K fap "); ou((FLASH_USD >> 1) & 1);
        os(" eopb0 "); ox(USD_EOPB0 & 0xFF, 2); os(" uart "); ou(uart_bytes); os(" ov "); ou(uart_overruns);
        oc('\n'); oflush(); ok();
    } else if (streq(c, "r")) {
        char *t = tok(&p);
        if (!num(t, &a)) { line("err r <addr> [n]"); return; }
        if (!num(tok(&p), &n)) n = 1;
        for (uint32_t i = 0; i < n && !out_dead; i++) {
            if (i % 8 == 0) { ox(a + 4 * i, 8); oc(':'); }
            oc(' ');
            if (peek(a + 4 * i, 4, &v)) ox(v, 8); else os("--------");
            if (i % 8 == 7 || i + 1 == n) { oc('\n'); oflush(); WDT_CMD = 0xAAAA; }
        }
        ok();
    } else if (streq(c, "rb") || streq(c, "sf")) {
        int disk = c[0] == 's';
        char *t = tok(&p);
        if (!num(t, &a) || !num(tok(&p), &n)) { line("err <addr> <n>"); return; }
        if (disk) sflash_init();
        for (uint32_t i = 0; i < n && !out_dead; ) {
            uint8_t b[32];
            uint32_t k = n - i < 32 ? n - i : 32;
            if (disk) sflash_read(a + i, b, k);
            else for (uint32_t j = 0; j < k; j++) {
                if (!peek(a + i + j, 1, &v)) { fault_line(); return; }
                b[j] = (uint8_t)v;
            }
            ox(a + i, 8); oc(':'); oc(' ');
            for (uint32_t j = 0; j < k; j++) ox(b[j], 2);
            oc('\n'); oflush();
            i += k;
            WDT_CMD = 0xAAAA;
        }
        ok();
    } else if (streq(c, "w8") || streq(c, "w16") || streq(c, "w32")) {
        int size = c[1] == '8' ? 1 : c[1] == '1' ? 2 : 4;
        char *t = tok(&p);
        if (!num(t, &a) || !num(tok(&p), &v)) { line("err <addr> <value>"); return; }
        if (poke(a, size, v)) ok(); else fault_line();
    } else if (streq(c, "wb")) {
        uint8_t *d;
        char *t = tok(&p);
        int k = num(t, &a) ? hexbytes(tok(&p), &d) : -1;
        if (k < 0) { line("err wb <addr> <hexbytes>"); return; }
        for (int i = 0; i < k; i++) if (!poke(a + (uint32_t)i, 1, d[i])) { fault_line(); return; }
        ok();
    } else if (streq(c, "crc")) {
        char *t = tok(&p);
        if (!num(t, &a) || !num(tok(&p), &n)) { line("err crc <addr> <n>"); return; }
        uint32_t crc = 0xFFFFFFFF;
        for (uint32_t i = 0; i < n; i++) {
            if (!peek(a + i, 1, &v)) { fault_line(); return; }
            crc ^= v;
            for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1));
            if ((i & 0xFFFF) == 0) WDT_CMD = 0xAAAA;
        }
        os("crc "); ox(~crc, 8); oc('\n'); oflush(); ok();
    } else if (streq(c, "call")) {
        uint32_t args[4] = {0, 0, 0, 0};
        char *t = tok(&p);
        if (!num(t, &a)) { line("err call <addr> [a0 a1 a2 a3]"); return; }
        for (int i = 0; i < 4; i++) if (!num(tok(&p), &args[i])) break;
        faulted = 0; guard = G_CALL;
        v = raw_call(a | 1, args);
        guard = G_NONE;
        __asm volatile ("cpsie i");
        if (faulted) fault_line();
        else { os("r0 "); ox(v, 8); oc('\n'); oflush(); ok(); }
    } else if (streq(c, "g")) {
        for (int i = 0; i < 5; i++) {
            uint32_t port = GPIOA + 0x400u * (uint32_t)i;
            oc((char)('A' + i));
            oc(' '); ox(GPIO_CFGLR(port), 8); oc(' '); ox(GPIO_CFGHR(port), 8);
            oc(' '); ox(GPIO_IDT(port), 4); oc(' '); ox(REG32(port + 0x0C), 4);
            oc('\n'); oflush();
        }
        ok();
    } else if (streq(c, "k")) {
        os("keys "); ox(keys_read(), 4); oc('\n'); oflush(); ok();
    } else if (streq(c, "bat")) {
        os("bat "); ou(batt_adc_read()); oc('\n'); oflush(); ok();
    } else if (streq(c, "u")) {
        if (!num(tok(&p), &v)) { line("err u 0|1"); return; }
        stream = v != 0;
        ok();
    } else if (streq(c, "t")) {
        uint8_t *d;
        int k = hexbytes(tok(&p), &d);
        if (k <= 0) { line("err t <hexbytes>"); return; }
        os("sent "); ou((uint32_t)uart_send(d, (uint32_t)k)); oc('\n'); oflush(); ok();
    } else if (streq(c, "sfid")) {
        sflash_init();
        os("id "); ox(sflash_id(), 4); os(" sr "); ox(sflash_status(), 2); oc('\n'); oflush(); ok();
    } else if (streq(c, "key")) {
        if (!num(tok(&p), &v)) { line("err key <mask> [ms]"); return; }
        if (!num(tok(&p), &n)) n = 100;
        key_inject_end = millis() + n;
        key_inject_mask = v;
        ok();
    } else if (streq(c, "shot")) {
        static uint16_t px[LCD_W];
        if (!num(tok(&p), &a)) a = 0;
        if (!num(tok(&p), &n) || n > LCD_H) n = LCD_H;
        for (uint32_t y = a; y < n && !out_dead; y++) {
            lcd_read_row((uint16_t)y, px);
            oc('P'); ox(y, 2); oc(' ');
            for (int i = 0; i < LCD_W; ) {
                int k = 1;
                while (i + k < LCD_W && px[i + k] == px[i] && k < 255) k++;
                ox(px[i], 4); ox((uint32_t)k, 2);
                i += k;
            }
            oc('\n'); oflush();
            WDT_CMD = 0xAAAA;
        }
        ok();
    } else if (streq(c, "off") || streq(c, "boot") || streq(c, "reset")) {
        ok();
        delay_ms(50);
        if (c[0] == 'o') shut_down(" USB command: PC14 low, switching off   ");
        if (c[0] == 'b') { to_bootloader(); return; }
        usbcdc_detach();
        delay_ms(100);
        __asm volatile ("cpsid i");
        SCB_AIRCR = (SCB_AIRCR & 0x700) | 0x05FA0004;
        for (;;) { }
    } else line("err unknown command, ? lists them");
}

void mon_line(char *line) { run(line); }

void mon_poll(void) {
    static char buf[600];
    static uint32_t len;
    static uint8_t too_long;
    uint8_t b[64];
    uint32_t n;
    if (!usbcdc_host()) { len = 0; too_long = 0; stream = 0; return; }
    while ((n = usbcdc_read(b, sizeof b)) != 0) {
        for (uint32_t i = 0; i < n; i++) {
            char ch = (char)b[i];
            if (ch == '\r') continue;
            if (ch != '\n') {
                if (len < sizeof buf - 1) buf[len++] = ch; else too_long = 1;
                continue;
            }
            buf[len] = 0;
            if (too_long) { out_dead = 0; line("err line too long"); }
            else run(buf);
            len = 0; too_long = 0;
        }
    }
}
