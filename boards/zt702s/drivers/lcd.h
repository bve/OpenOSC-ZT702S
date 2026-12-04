#pragma once
#include <stdint.h>

#define LCD_W 320
#define LCD_H 240
#define RGB565(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))

#define C_BLACK  RGB565(0, 0, 0)
#define C_WHITE  RGB565(255, 255, 255)
#define C_GRAY   RGB565(110, 110, 110)
#define C_RED    RGB565(255, 40, 40)
#define C_GREEN  RGB565(40, 220, 40)
#define C_YELLOW RGB565(255, 220, 0)
#define C_CYAN   RGB565(0, 220, 255)

extern int lcd_ready;                           // set once lcd_init is through
void lcd_init(void);
void lcd_fill(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t c);
// Text on an 8x16 grid: 40 columns x 15 rows. Returns the next column.
int lcd_text(int col, int row, const char *s, uint16_t fg, uint16_t bg);
// The same font at a pixel position, each font pixel scale x scale display pixels.
void lcd_text_xy(int x, int y, const char *s, int scale, uint16_t fg, uint16_t bg);
// Address window; the pixels then go to LCD_DATA, row by row.
#define LCD_DATA (*(volatile uint16_t *)0x60020000)
void lcd_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void lcd_read_row(uint16_t y, uint16_t *px);     // one row of 320 pixels back from the display (RGB565)
char *fmt_u(char *buf, uint32_t v, int width);   // right-aligned decimal
char *fmt_x(char *buf, uint32_t v, int digits);  // hex, zero-padded
