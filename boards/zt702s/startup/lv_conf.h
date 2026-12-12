// LVGL for OpenOSC's views on the XE-702S: RGB565 drawn in strips, no DMA2D, no file system.
#pragma once
#define LV_CONF_H
#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_RGB565
#define LV_USE_OS LV_OS_NONE
#define LV_MEM_SIZE (41 * 1024U + 512U) /* Peak use 28.6 KiB measured (Settings > Device > Memory); 1 KiB went to the DCF77 Roll history. */
#define LV_USE_DRAW_DMA2D 0
/* Redraw at most every 16 ms. LVGL's default is 33 ms (30 fps), OpenOSC's own configuration 6 ms. Only a screen
   that changed is drawn, so the multimeter's digits still redraw only with a reading (about 3 a second). */
#define LV_DEF_REFR_PERIOD 16
/* The analog dial's arcs: a table of 6 bytes a pixel of radius for each of the cached circles. */
#define LV_DRAW_SW_CIRCLE_CACHE_SIZE 2
#define LV_USE_LOG 0
#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1
#ifdef __cplusplus
extern "C"
#endif
void lvgl_failed(void);
#define LV_ASSERT_HANDLER lvgl_failed();
#define LV_USE_THEME_DEFAULT 0
#define LV_USE_THEME_SIMPLE 0
#define LV_USE_THEME_MONO 0
#define LV_FONT_CUSTOM_DECLARE LV_FONT_DECLARE(openosc_ui_12)
#define LV_FONT_DEFAULT &openosc_ui_12
#define LV_USE_FONT_COMPRESSED 1
#define LV_USE_FS_FATFS 0
#define LV_USE_BMP 0
#define LV_USE_SYSMON 0
#define LV_USE_PERF_MONITOR 0
#define LV_USE_MEM_MONITOR 0
#define LV_BUILD_EXAMPLES 0
#define LV_USE_DEMO_WIDGETS 0
#define LV_USE_DEMO_BENCHMARK 0
#define LV_USE_CHECK_ARG 0
/* Only what the views draw: RGB565 strips, RGB565 and alpha-only images. */
#define LV_DRAW_SW_SUPPORT_ARGB8888 0
#define LV_DRAW_SW_SUPPORT_ARGB8888_PREMULTIPLIED 0
#define LV_DRAW_SW_SUPPORT_XRGB8888 0
#define LV_DRAW_SW_SUPPORT_RGB888 0
#define LV_DRAW_SW_SUPPORT_RGB565A8 0
#define LV_DRAW_SW_SUPPORT_RGB565_SWAPPED 0
#define LV_DRAW_SW_SUPPORT_AL88 0
#define LV_DRAW_SW_SUPPORT_L8 0
#define LV_DRAW_SW_SUPPORT_I1 0
#define LV_USE_FLEX 0
#define LV_USE_GRID 0
#define LV_USE_OBSERVER 0
#define LV_USE_ANIMIMG 0
#define LV_USE_ARC 0
#define LV_USE_ARCLABEL 0
#define LV_USE_BUTTONMATRIX 0
#define LV_USE_CALENDAR 0
#define LV_USE_CANVAS 0
#define LV_USE_CHART 0
#define LV_USE_CHECKBOX 0
#define LV_USE_DROPDOWN 0
#define LV_USE_IMAGEBUTTON 0
#define LV_USE_KEYBOARD 0
#define LV_USE_LED 0
#define LV_USE_LIST 0
#define LV_USE_MENU 0
#define LV_USE_MSGBOX 0
#define LV_USE_ROLLER 0
#define LV_USE_SCALE 0
#define LV_USE_SPAN 0
#define LV_USE_SPINBOX 0
#define LV_USE_SPINNER 0
#define LV_USE_TABLE 0
#define LV_USE_TABVIEW 0
#define LV_USE_TEXTAREA 0
#define LV_USE_TILEVIEW 0
#define LV_USE_WIN 0
