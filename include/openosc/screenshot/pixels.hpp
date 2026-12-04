#pragma once
#include "openosc/screenshot/bitmap_layout.hpp"

namespace openosc::screenshot {
// The screenshot being written and the picture being viewed, row by row. They are one full image in memory
// (previewMemory); on the ZT702S, which has no room for one, the rows come from the display's own memory and
// go to it (boards/zt702s/src/lvgl_display.cpp), and the display stays as it is meanwhile (LvglDisplay::hold).
uint16_t *previewMemory();
#if OPENOSC_BOARD == 702
const uint16_t *frameRow(const uint16_t *image, unsigned row); // Valid until the row after the next is asked for.
void previewAt(unsigned x, unsigned y);
uint16_t *previewRow(uint16_t *image, unsigned row, unsigned width);
void previewDone(unsigned row, unsigned width);
#else
inline const uint16_t *frameRow(const uint16_t *image, unsigned row) { return image + row * BitmapLayout::Width; }
inline uint16_t *previewRow(uint16_t *image, unsigned row, unsigned width) { return image + row * width; }
inline void previewDone(unsigned, unsigned) {}
#endif
} // namespace openosc::screenshot
