#pragma once
#include "lvgl.h"
#include "openosc/settings/theme.hpp"
#include "openosc/ui/components/jack_diagram.hpp"

namespace openosc::ui {
// The DMM's lead notice: the function now selected measures through another jack than the one
// before it, so the red lead has to move (V/Ohm, mA, 10A). The instrument cannot sense where the
// leads are: this is advice on a function change, nothing more. It says which jack, draws the
// four jacks with an arrow from the old one to the new one, and, for a current function, warns
// never to put that jack across a voltage source. A panel over the DMM's body that covers neither
// the function sign (where the high-voltage sign stands) nor the status bar or the keys; the
// readings go on under it. Created with the first notice, deleted when it goes (its three children
// are needed only for those seconds).
class LeadNotice {
public:
    static constexpr int Width = 304, Padding = 4, TitleRow = 17, CautionGap = 2;
    static constexpr float TextContrast = 4.5f; // WCAG AA for text: the caution line against the panel.
    // Needed: the two functions are known and their live jacks differ.
    static bool needed(dmm::Function from, dmm::Function to) {
        const auto was = dmm::Terminals::live(from), now = dmm::Terminals::live(to);
        return was != dmm::Jack::None && now != dmm::Jack::None && was != now;
    }
    void clear() { if (object_) lv_obj_delete(object_); }
    // Inside rows [top, bottom) of the screen, as far from `keep` (the function sign's box, screen
    // coordinates) as it can be, with the small drawing where the large one has no room. `alert`: the
    // live jack's colour (the DMM's). False: not needed, or no room.
    bool show(lv_obj_t *parent, dmm::Function from, dmm::Function to, const Theme &theme, uint32_t alert, int top, int bottom,
              const lv_area_t &keep);
    void hide() { clear(); }
    bool visible() const { return object_ != nullptr; }
    lv_obj_t *object() const { return object_; }
    const JackDiagram &jacks() const { return jacks_; } // Tests: what is drawn as in use.
    bool cautioned() const { return caution_ != nullptr; } // The voltage-source line is on show.
    uint32_t cautionColor() const { return warn_; }        // Tests: the caution's ink (and the live jack's),
    uint32_t panelColor() const { return panel_; }         // and the panel it stands on.

private:
    lv_obj_t *object_ = nullptr, *title_ = nullptr, *caution_ = nullptr;
    JackDiagram jacks_;
    uint32_t warn_ = 0, panel_ = 0;
};
} // namespace openosc::ui
