#pragma once
#include "lvgl.h"
#include "openosc/display/boot_splash.hpp"
#include <cstdint>

namespace openosc {
// LVGL on the panel's own memory (320x240 behind the parallel bus): strips, no frame buffer. The picture on
// screen is the only copy, so whoever reads it back (screenshots) or writes to it directly (the image viewer)
// holds LVGL off meanwhile.
class LvglDisplay {
public:
    bool showBootSplash(bool inherited, boot_splash::Style style);
    bool initialize();
    void render();
    // The last third of the strip the views are drawn in, for the wireless module while it is on (the frame
    // rate falls by about a sixth). From the main loop only, never while a frame is drawn.
    static constexpr size_t SpareBytes = 2560;
    static void *borrowSpare();
    static void returnSpare();
    void enabled(bool enabled);
    void settle() {}
    void hold(bool held);       // True: render() draws nothing. The changes wait.
    uint32_t flushes() const { return frames_; }
private:
    static void flush(lv_display_t *, const lv_area_t *, uint8_t *pixels);
    lv_display_t *display_ = nullptr;
    uint32_t frames_ = 0;
    bool held_ = false, lit_ = false, on_ = true;
};
}
