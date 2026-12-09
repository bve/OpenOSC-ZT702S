#pragma once
#include "lvgl.h"
#include "openosc/measurement/dmm/terminals.hpp"

namespace openosc::ui {
// The instrument's four input jacks as they stand on it (10A, mA, COM, V/Ohm), each with its name:
// the two a function measures through filled (COM, and the live one in the alert colour), the
// others as muted rings. An unknown function fills none (dmm::Terminals::used). One self-drawn
// object, no children. Three sizes: Stacked (the DMM's sign row: names under the jacks), Inline
// (one text line: each name after its jack, the analog dial's corner) and Large (the lead notice:
// with `previous`, an arrow from the jack the red lead was in to the one it goes to). Used: Stacked,
// but only the two jacks in use, in their order (the DMM's sign row: clearer, and room on 320 px).
class JackDiagram {
public:
    enum class Style : uint8_t { Stacked, Inline, Large, Used };
    struct Colors {
        uint32_t common = 0, live = 0, idle = 0;   // COM's fill, the live jack's fill, an unused ring.
        uint32_t label = 0, idleLabel = 0;         // The names of the jacks in use, of the others.
        uint32_t hole = 0;                         // The socket inside a filled jack (the background).
        bool operator==(const Colors &o) const {
            return common == o.common && live == o.live && idle == o.idle && label == o.label && idleLabel == o.idleLabel && hole == o.hole;
        }
    };
    static int width(Style style);
    static int height(Style style);
    lv_obj_t *create(lv_obj_t *parent, Style style = Style::Stacked);
    void clear() { if (object_) lv_obj_delete(object_); }
    void style(Style style);
    // `previous`: Large only, the function left (its live jack is where the arrow starts).
    void show(dmm::Function function, const Colors &colors, dmm::Function previous = dmm::Function::Unknown);
    void visible(bool value) { if (object_ && lv_obj_is_hidden(object_) == value) lv_obj_set_hidden(object_, !value); }
    bool visible() const { return object_ && !lv_obj_is_hidden(object_); }
    void place(int x, int y);
    lv_obj_t *object() const { return object_; }
    dmm::Function function() const { return function_; }
    // Drawn as in use (tests: never a jack the function does not use).
    bool filled(dmm::Jack jack) const { return dmm::Terminals::used(function_, jack); }

private:
    static void draw(lv_event_t *event);
    lv_obj_t *object_ = nullptr;
    Style style_ = Style::Stacked;
    dmm::Function function_ = dmm::Function::Unknown, previous_ = dmm::Function::Unknown;
    Colors colors_;
};
} // namespace openosc::ui
