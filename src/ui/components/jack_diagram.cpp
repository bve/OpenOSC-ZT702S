#include "openosc/ui/components/jack_diagram.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include <algorithm>

namespace openosc::ui {
namespace {
using dmm::Jack;
using dmm::Terminals;
using Style = JackDiagram::Style;
// Ring: the jack's diameter; Hole: the socket in a filled one; Rim: an unused ring's line.
struct Geometry { int ring, hole, rim; unsigned font; };
constexpr Geometry geometry(Style style) {
    return style == Style::Large ? Geometry{20, 8, 2, 12} : style == Style::Inline ? Geometry{9, 3, 1, 11} : Geometry{13, 5, 2, 11};
}
constexpr int LabelGap = 1;                  // Stacked, Large: between a jack and its name.
constexpr int InlineGap = 2, InlineSpace = 5; // Inline: a jack to its name, a name to the next jack.
const lv_font_t *face(Style style) { return Elements::font(geometry(style).font); }
int nameWidth(Style style, unsigned jack) { return TextFit::width(Terminals::name(Jack(jack)), face(style)); }
// Stacked, Large: every jack in a column as wide as the widest name (and never narrower than the ring).
int pitch(Style style) {
    if (style == Style::Large) return 60;
    int widest = geometry(style).ring;
    for (unsigned i = 0; i < Terminals::Jacks; ++i) widest = std::max(widest, nameWidth(style, i));
    return widest + 1;
}
void disc(lv_layer_t *layer, int x, int y, int size, uint32_t color, int rim = 0) {
    lv_draw_rect_dsc_t box;
    lv_draw_rect_dsc_init(&box);
    box.radius = LV_RADIUS_CIRCLE;
    if (rim) { box.bg_opa = LV_OPA_TRANSP; box.border_color = lv_color_hex(color); box.border_width = rim; box.border_opa = LV_OPA_COVER; }
    else { box.bg_color = lv_color_hex(color); box.bg_opa = LV_OPA_COVER; }
    const lv_area_t area = {lv_coord_t(x), lv_coord_t(y), lv_coord_t(x + size - 1), lv_coord_t(y + size - 1)};
    lv_draw_rect(layer, &box, &area);
}
void name(lv_layer_t *layer, Style style, unsigned jack, int x, int y, int width, uint32_t color, bool centred) {
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.font = face(style);
    label.color = lv_color_hex(color);
    label.text = Terminals::name(Jack(jack));
    label.align = centred ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT;
    label.flag = LV_TEXT_FLAG_EXPAND;
    const lv_area_t box = {lv_coord_t(x), lv_coord_t(y), lv_coord_t(x + width - 1), lv_coord_t(y + lv_font_get_line_height(label.font) - 1)};
    lv_draw_label(layer, &label, &box);
}
} // namespace
int JackDiagram::width(Style style) {
    if (style == Style::Used) return 2 * pitch(style);
    if (style != Style::Inline) return int(Terminals::Jacks) * pitch(style);
    int width = int(Terminals::Jacks) * (geometry(style).ring + InlineGap) + int(Terminals::Jacks - 1) * InlineSpace;
    for (unsigned i = 0; i < Terminals::Jacks; ++i) width += nameWidth(style, i);
    return width;
}
int JackDiagram::height(Style style) {
    const int line = lv_font_get_line_height(face(style));
    if (style == Style::Inline) return line;
    return geometry(style).ring + LabelGap + line;
}
lv_obj_t *JackDiagram::create(lv_obj_t *parent, Style style) {
    object_ = lv_obj_create(parent);
    lv_obj_remove_style_all(object_);
    lv_obj_set_clickable(object_, false);
    lv_obj_set_scrollable(object_, false);
    style_ = style;
    lv_obj_set_size(object_, width(style), height(style));
    lv_obj_add_event_cb(object_, draw, LV_EVENT_DRAW_MAIN, this);
    lv_obj_add_event_cb(object_, [](lv_event_t *event) {
        static_cast<JackDiagram *>(lv_event_get_user_data(event))->object_ = nullptr;
    }, LV_EVENT_DELETE, this);
    return object_;
}
void JackDiagram::style(Style style) {
    if (style == style_ || !object_) return;
    style_ = style;
    lv_obj_set_size(object_, width(style), height(style));
    lv_obj_invalidate(object_);
}
void JackDiagram::show(dmm::Function function, const Colors &colors) {
    if (function == function_ && colors == colors_) return;
    function_ = function; colors_ = colors;
    if (object_) lv_obj_invalidate(object_);
}
void JackDiagram::place(int x, int y) {
    if (!object_) return;
    if (lv_obj_get_style_x(object_, LV_PART_MAIN) != x || lv_obj_get_style_y(object_, LV_PART_MAIN) != y) lv_obj_set_pos(object_, x, y);
}
void JackDiagram::draw(lv_event_t *event) {
    const auto &self = *static_cast<JackDiagram *>(lv_event_get_user_data(event));
    auto *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(self.object_, &area);
    const auto g = geometry(self.style_);
    const auto &c = self.colors_;
    const auto jack = [&](unsigned i, int x, int y) {
        const bool on = Terminals::used(self.function_, Jack(i)); // COM and the function's own jack, nothing else.
        if (!on) { disc(layer, x, y, g.ring, c.idle, g.rim); return; }
        disc(layer, x, y, g.ring, Jack(i) == Jack::Common ? c.common : c.live);
        disc(layer, x + (g.ring - g.hole) / 2, y + (g.ring - g.hole) / 2, g.hole, c.hole);
    };
    const auto ink = [&](unsigned i) { return Terminals::used(self.function_, Jack(i)) ? c.label : c.idleLabel; };
    if (self.style_ == Style::Inline) {
        // The rings centred on the names' capitals.
        const auto *font = face(self.style_);
        const int line = lv_font_get_line_height(font);
        lv_font_glyph_dsc_t capital;
        const int bottom = line - font->base_line; // The baseline, from the line's top.
        const int top = lv_font_get_glyph_dsc(font, &capital, 'H', 0) && capital.box_h ? bottom - capital.ofs_y - capital.box_h : 0;
        int x = area.x1;
        for (unsigned i = 0; i < Terminals::Jacks; ++i) {
            jack(i, x, area.y1 + (top + bottom - g.ring) / 2);
            x += g.ring + InlineGap;
            const int w = nameWidth(self.style_, i);
            name(layer, self.style_, i, x, area.y1, w + 1, ink(i), false);
            x += w + InlineSpace;
        }
        return;
    }
    const int step = pitch(self.style_);
    const int top = area.y1;
    const auto centre = [&](unsigned i) { return area.x1 + int(i) * step + step / 2; };
    for (unsigned i = 0, column = 0; i < Terminals::Jacks; ++i) {
        if (self.style_ == Style::Used && !Terminals::used(self.function_, Jack(i))) continue;
        jack(i, centre(column) - g.ring / 2, top);
        name(layer, self.style_, i, area.x1 + int(column) * step, top + g.ring + LabelGap, step, ink(i), true);
        ++column;
    }
}
} // namespace openosc::ui
