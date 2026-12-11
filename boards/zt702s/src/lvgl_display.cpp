#include "openosc/ui/lvgl_display.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/platform/power.hpp"
#include "openosc/screenshot/pixels.hpp"
#include "openosc/ui/render_idle.hpp"
extern "C" {
#include "board.h"
#include "lcd.h"
#include "scope.h"
}

namespace openosc {
namespace {
constexpr unsigned Lines = 12;
alignas(8) uint16_t strip[LCD_W * Lines];
static_assert(LvglDisplay::SpareBytes == sizeof(uint16_t) * LCD_W * (Lines - 8));
void lines(lv_display_t *display, size_t bytes) {
    lv_display_set_buffers(display, strip, nullptr, uint32_t(bytes), LV_DISPLAY_RENDER_MODE_PARTIAL);
}
}
bool LvglDisplay::showBootSplash(bool) {
    backlight(0);
    lcd_init();
    GPIO_SCR(GPIOB) = 1U << 11;                     // As the stock firmware, once the display is set up.
    scope_init();                                   // Also the backlight's PWM.
    uart_init();
    lcd_fill(0, 0, LCD_W, LCD_H, C_BLACK);
    lcd_text_xy(76, 84, "OpenOSC", 3, C_CYAN, C_BLACK);
    static constexpr char Line[] = "ZT-702S / XE-702S  " OPENOSC_VERSION; // Both names of the device; 8 px a character.
    const int lineX = (LCD_W - 8 * int(sizeof Line - 1)) / 2;
    lcd_text_xy(lineX > 0 ? lineX : 0, 140, Line, 1, C_GRAY, C_BLACK);
    PowerControl::backlight(true);
    return true;
}
bool LvglDisplay::initialize() {
    lv_init();
    lv_tick_set_cb(Board::milliseconds);
    display_ = lv_display_create(LCD_W, LCD_H);
    if (!display_) return false;
    lv_display_set_user_data(display_, this);
    lv_display_set_color_format(display_, LV_COLOR_FORMAT_RGB565);
    lines(display_, sizeof strip);
    lv_display_set_flush_cb(display_, flush);
    return true;
}
void LvglDisplay::flush(lv_display_t *display, const lv_area_t *a, uint8_t *pixels) {
    auto *self = static_cast<LvglDisplay *>(lv_display_get_user_data(display));
    const auto *p = reinterpret_cast<const uint16_t *>(pixels);
    lcd_window(uint16_t(a->x1), uint16_t(a->y1), uint16_t(a->x2), uint16_t(a->y2));
    uint32_t n = uint32_t(a->x2 - a->x1 + 1) * uint32_t(a->y2 - a->y1 + 1);
    for (; n >= 8; n -= 8, p += 8) {
        LCD_DATA = p[0]; LCD_DATA = p[1]; LCD_DATA = p[2]; LCD_DATA = p[3];
        LCD_DATA = p[4]; LCD_DATA = p[5]; LCD_DATA = p[6]; LCD_DATA = p[7];
    }
    while (n--) LCD_DATA = *p++;
    if (lv_display_flush_is_last(display)) ++self->frames_;
    RenderIdle::run(Board::milliseconds());
    lv_display_flush_ready(display);
}
void *LvglDisplay::borrowSpare() {
    auto *display = lv_display_get_default();
    if (!display) return nullptr;
    lines(display, sizeof strip - SpareBytes);
    return strip + (sizeof strip - SpareBytes) / sizeof *strip;
}
void LvglDisplay::returnSpare() {
    if (auto *display = lv_display_get_default()) lines(display, sizeof strip);
}
void LvglDisplay::render() { if (on_ && !held_) lv_timer_handler(); }
void LvglDisplay::hold(bool held) { held_ = held; }
void LvglDisplay::enabled(bool enabled) {
    on_ = enabled;
    PowerControl::backlight(enabled);
}

namespace screenshot {
namespace {
uint16_t rows[2][BitmapLayout::Width];
int held[2] = {-1, -1};
unsigned originX, originY;
}
uint16_t *previewMemory() { held[0] = held[1] = -1; return rows[0]; }
const uint16_t *frameRow(const uint16_t *, unsigned row) {
    auto *pixels = rows[row & 1];
    if (held[row & 1] != int(row)) { lcd_read_row(uint16_t(row), pixels); held[row & 1] = int(row); }
    return pixels;
}
void previewAt(unsigned x, unsigned y) { originX = x; originY = y; }
uint16_t *previewRow(uint16_t *, unsigned, unsigned) { held[0] = -1; return rows[0]; }
void previewDone(unsigned row, unsigned width) {
    lcd_window(uint16_t(originX), uint16_t(originY + row), uint16_t(originX + width - 1), uint16_t(originY + row));
    for (unsigned x = 0; x < width; ++x) LCD_DATA = rows[0][x];
}
} // namespace screenshot
}
