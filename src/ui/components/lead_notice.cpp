#include "openosc/ui/components/lead_notice.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/parameter_bar.hpp"
#include "openosc/ui/components/text_fit.hpp"
#include <algorithm>

namespace openosc::ui {
bool LeadNotice::show(lv_obj_t *parent, dmm::Function from, dmm::Function to, const Theme &theme, uint32_t alert, int top, int bottom,
                      const lv_area_t &keep) {
    clear();
    if (!parent || !needed(from, to)) return false;
    using dmm::Jack;
    const Jack red = dmm::Terminals::live(to);
    const bool current = red == Jack::Milliamps || red == Jack::TenAmps;
    const int inner = Width - 2 * (Padding + 1);
    // The title in 14, else 12, else the condensed 11; the caution in the condensed 11 on up to two lines.
    char title[96], caution[160] = "";
    i18n::format<TextId::MeterMoveLead>(title, sizeof title, dmm::Terminals::name(red));
    auto titlePolicy = TextPolicy::faces(Elements::font(14), Elements::font(12));
    titlePolicy.fonts[titlePolicy.fontCount++] = Elements::font(11);
    titlePolicy.critical = true;
    const auto titleChoice = TextFit::choose(TextCandidates::of(title), titlePolicy, inner, TitleRow);
    TextDiagnostics::report("LeadNotice.title", TextCandidates::of(title), titlePolicy, titleChoice, inner, TitleRow);
    auto cautionPolicy = TextPolicy::single(Elements::font(11));
    cautionPolicy.wrap = cautionPolicy.critical = true;
    const int cautionRows = 2 * lv_font_get_line_height(Elements::font(11));
    TextChoice cautionChoice;
    if (current) {
        i18n::format<TextId::MeterLeadCaution>(caution, sizeof caution, dmm::Terminals::name(red));
        cautionChoice = TextFit::choose(TextCandidates::of(caution), cautionPolicy, inner, cautionRows);
        TextDiagnostics::report("LeadNotice.caution", TextCandidates::of(caution), cautionPolicy, cautionChoice, inner, cautionRows);
    }
    const int cautionHeight = current ? std::min(cautionRows, std::max<int>(cautionChoice.height, lv_font_get_line_height(Elements::font(11)))) : 0;
    // Against the bottom of the rows it may use, or against their top when the function sign (and
    // the high-voltage sign after it) is down there. Where the large drawing would cover the sign
    // (a block order that puts the sign mid-screen), the small one without the arrow; else no notice.
    auto style = JackDiagram::Style::Large;
    int diagram = 0, height = 0, y = 0;
    const auto covers = [&](int at) { return at <= keep.y2 && at + height - 1 >= keep.y1; };
    const auto fits = [&] {
        diagram = JackDiagram::height(style);
        height = 2 * (Padding + 1) + TitleRow + diagram + (current ? CautionGap + cautionHeight : 0);
        y = bottom - height;
        if (covers(y)) y = top;
        return y >= top && y + height <= bottom && !covers(y);
    };
    if (!fits()) {
        style = JackDiagram::Style::Stacked;
        if (!fits()) return false;
    }
    object_ = lv_obj_create(parent);
    lv_obj_remove_style_all(object_);
    lv_obj_set_clickable(object_, false);
    lv_obj_set_scrollable(object_, false);
    Elements::overlayPanel(object_, theme);
    lv_obj_set_style_pad_all(object_, Padding, 0);
    lv_obj_set_size(object_, Width, height);
    lv_obj_set_pos(object_, (lv_obj_get_width(parent) - Width) / 2, y);
    lv_obj_add_event_cb(object_, [](lv_event_t *event) {
        auto &self = *static_cast<LeadNotice *>(lv_event_get_user_data(event));
        self.object_ = self.title_ = self.caution_ = nullptr;
    }, LV_EVENT_DELETE, this);
    title_ = Elements::label(object_, "", 0, 0);
    lv_obj_set_size(title_, inner, TitleRow);
    lv_obj_set_style_text_align(title_, LV_TEXT_ALIGN_CENTER, 0);
    Elements::textColor(title_, theme.foreground);
    TextFit::apply(title_, titleChoice);
    // The live jack and the caution in the DMM's alert colour where the panel keeps it readable.
    // Text needs 4.5:1 (the caution is a sentence in the condensed face): an alert colour too faint
    // on the panel goes towards the panel's ink, as little as it takes, and stays the alert's hue.
    uint32_t warn = alert;
    for (unsigned step = 1; step <= 8 && ParameterBar::contrast(warn, theme.panel) < TextContrast; ++step)
        warn = lv_color_to_u32(lv_color_mix(lv_color_hex(ParameterBar::ink(theme.panel)), lv_color_hex(alert), uint8_t(step * 255 / 8))) & 0xffffff;
    warn_ = warn; panel_ = theme.panel;
    const uint32_t idle = lv_color_to_u32(lv_color_mix(lv_color_hex(theme.muted), lv_color_hex(theme.panel), 140)) & 0xffffff;
    jacks_.create(object_, style);
    jacks_.show(to, {theme.foreground, warn, idle, theme.foreground, theme.muted, theme.panel}, from);
    jacks_.place((inner - JackDiagram::width(style)) / 2, TitleRow);
    if (current) {
        caution_ = Elements::label(object_, "", 0, TitleRow + diagram + CautionGap);
        lv_obj_set_size(caution_, inner, cautionHeight);
        lv_obj_set_style_text_align(caution_, LV_TEXT_ALIGN_CENTER, 0);
        Elements::textColor(caution_, warn);
        TextFit::apply(caution_, cautionChoice);
    }
    lv_obj_move_foreground(object_);
    return true;
}
} // namespace openosc::ui
