// ST7789 on XMC bank 1 (16-bit 8080 bus, RS = A16). Bus timing, reset pulse and register values are
// those of stock firmware V58 (LCD init at 0x08012DE4). Driver structure after the FNIRSI DSO-510
// firmware by Jacob Rossel (MIT), which uses the same bus pins.
#include "lcd.h"
#include "board.h"
#include "font8x16.h"

#define XMC_BK1CTRL1   REG32(0xA0000000)
#define XMC_BK1TMG1    REG32(0xA0000004)
#define XMC_BK1TMGWR1  REG32(0xA0000104)
#define LCD_CMD  REG16(0x6001FFFE)   // A16 = 0

int lcd_ready;

static void cmd(uint8_t c) { LCD_CMD = c; }
static void dat(uint8_t d) { LCD_DATA = d; }

void lcd_init(void) {
    static const uint8_t pd_xmc[] = {0, 1, 4, 5, 7, 8, 9, 10, 11, 14, 15};
    for (unsigned i = 0; i < sizeof pd_xmc; i++) gpio_mode(GPIOD, pd_xmc[i], CFG_AF_PP);
    for (unsigned p = 7; p <= 15; p++) gpio_mode(GPIOE, p, CFG_AF_PP);
    GPIO_SCR(LCD_RST_PORT) = 1u << LCD_RST_PIN;
    gpio_mode(LCD_RST_PORT, LCD_RST_PIN, CFG_OUT_PP);

    XMC_BK1CTRL1 = 0x5010;          /* 16 bit, write enable, separate write timing */
    XMC_BK1TMG1 = 0x00005A0F;       /* read: 90 cycles of data, 375 ns. The stock 8 gives the last pixel's red now and then. */
    XMC_BK1TMGWR1 = 0x00000202;     /* write: address setup 2, data setup 2 */
    XMC_BK1CTRL1 |= 1;

    GPIO_CLR(GPIOB) = 1u << 11;     /* stock: PB11 low during the init */
    delay_ms(100);
    GPIO_SCR(LCD_RST_PORT) = 1u << LCD_RST_PIN; delay_ms(10);
    GPIO_CLR(LCD_RST_PORT) = 1u << LCD_RST_PIN; delay_ms(20);
    GPIO_SCR(LCD_RST_PORT) = 1u << LCD_RST_PIN; delay_ms(120);

    cmd(0x11); delay_ms(120);
    cmd(0x36); dat(0x00);
    cmd(0x3A); dat(0x05);
    cmd(0x21);
    cmd(0xB2); dat(0x0C); dat(0x0C); dat(0x00); dat(0x33); dat(0x33);
    cmd(0xB7); dat(0x35);
    cmd(0xBB); dat(0x21);
    cmd(0xC0); dat(0x2C);
    cmd(0xC2); dat(0x01);
    cmd(0xC3); dat(0x0B);
    cmd(0xC4); dat(0x20);
    cmd(0xC6); dat(0x0F);
    cmd(0xD0); dat(0xA4); dat(0xA1);
    cmd(0xD6); dat(0xA1);
    static const uint8_t gp[] = {0xD0,0x06,0x0B,0x09,0x08,0x30,0x30,0x5B,0x4B,0x18,0x14,0x14,0x2C,0x32};
    static const uint8_t gn[] = {0xD0,0x05,0x0A,0x0A,0x07,0x28,0x32,0x2C,0x49,0x18,0x13,0x13,0x2C,0x33};
    cmd(0xE0); for (unsigned i = 0; i < sizeof gp; i++) dat(gp[i]);
    cmd(0xE1); for (unsigned i = 0; i < sizeof gn; i++) dat(gn[i]);
    cmd(0x29); delay_ms(2);
    cmd(0x36); dat(0xB0);           /* landscape */
    lcd_fill(0, 0, LCD_W, LCD_H, C_BLACK);
    GPIO_SCR(GPIOC) = 1u << 9;      /* stock: PC9 high at the end of the init; board_init already set it */
    lcd_ready = 1;
}

void lcd_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    cmd(0x2A); dat(x0 >> 8); dat(x0); dat(x1 >> 8); dat(x1);
    cmd(0x2B); dat(y0 >> 8); dat(y0); dat(y1 >> 8); dat(y1);
    cmd(0x2C);
}

void lcd_fill(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t c) {
    lcd_window(x, y, x + w - 1, y + h - 1);
    for (uint32_t n = (uint32_t)w * h; n; n--) LCD_DATA = c;
}

int lcd_text(int col, int row, const char *s, uint16_t fg, uint16_t bg) {
    for (; *s && col < LCD_W / FONT_W; s++, col++) {
        unsigned ch = (uint8_t)*s;
        if (ch < FONT_FIRST || ch > FONT_LAST) ch = '?';
        const uint8_t *g = font8x16[ch - FONT_FIRST];
        lcd_window(col * FONT_W, row * FONT_H, col * FONT_W + FONT_W - 1, row * FONT_H + FONT_H - 1);
        for (int y = 0; y < FONT_H; y++)
            for (int x = 0; x < FONT_W; x++)
                LCD_DATA = (g[y] & (0x80 >> x)) ? fg : bg;
    }
    return col;
}

void lcd_text_xy(int x, int y, const char *s, int scale, uint16_t fg, uint16_t bg) {
    if (scale <= 0 || y < 0 || y + FONT_H * scale > LCD_H) return;
    for (; *s && x + FONT_W * scale <= LCD_W; s++, x += FONT_W * scale) {
        if (x < 0) continue;
        unsigned ch = (uint8_t)*s;
        if (ch < FONT_FIRST || ch > FONT_LAST) ch = '?';
        const uint8_t *g = font8x16[ch - FONT_FIRST];
        lcd_window(x, y, x + FONT_W * scale - 1, y + FONT_H * scale - 1);
        for (int py = 0; py < FONT_H * scale; py++)
            for (int px = 0; px < FONT_W * scale; px++)
                LCD_DATA = (g[py / scale] & (0x80 >> (px / scale))) ? fg : bg;
    }
}

/* As the stock firmware reads the display for its screenshots (0x08014F80): command 0x2E, one dummy read,
   then three 16-bit reads per two pixels (R G | B R | G B, 8 bits each). */
void lcd_read_row(uint16_t y, uint16_t *px) {
    cmd(0x2A); dat(0); dat(0); dat((LCD_W - 1) >> 8); dat((LCD_W - 1) & 0xFF);
    cmd(0x2B); dat(y >> 8); dat(y); dat(y >> 8); dat(y);
    cmd(0x2E);
    (void)LCD_DATA;
    for (int i = 0; i < LCD_W; i += 2) {
        uint32_t w0 = LCD_DATA, w1 = LCD_DATA, w2 = LCD_DATA;
        px[i] = (uint16_t)((w0 & 0xF800) | ((w0 & 0xFC) << 3) | (w1 >> 11));
        px[i + 1] = (uint16_t)(((w1 & 0xF8) << 8) | ((w2 & 0xFC00) >> 5) | ((w2 >> 3) & 0x1F));
    }
    cmd(0x00);
}

char *fmt_u(char *buf, uint32_t v, int width) {
    char t[11]; int n = 0;
    do { t[n++] = '0' + v % 10; v /= 10; } while (v);
    int i = 0;
    while (width-- > n) buf[i++] = ' ';
    while (n) buf[i++] = t[--n];
    buf[i] = 0;
    return buf;
}

char *fmt_x(char *buf, uint32_t v, int digits) {
    for (int i = digits - 1; i >= 0; i--, v >>= 4) buf[i] = "0123456789ABCDEF"[v & 15];
    buf[digits] = 0;
    return buf;
}
