// The XE-702S build carries no Chinese: the faces' CJK fallbacks are fonts without glyphs.
#include "lvgl.h"
static bool no_glyph(const lv_font_t *font, lv_font_glyph_dsc_t *dsc, uint32_t letter, uint32_t next) {
    (void)font; (void)dsc; (void)letter; (void)next;
    return false;
}
const lv_font_t openosc_cjk_12 = {.get_glyph_dsc = no_glyph, .line_height = 12};
const lv_font_t openosc_cjk_14 = {.get_glyph_dsc = no_glyph, .line_height = 14};
const lv_font_t openosc_cjk_24 = {.get_glyph_dsc = no_glyph, .line_height = 24};
