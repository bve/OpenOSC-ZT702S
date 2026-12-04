#pragma once
#include "src/draw/lv_draw_private.h"
#include <algorithm>
#include <cstdlib>

// One-pixel opaque lines straight into an RGB565 layer. On a Cortex-M4 LVGL's own line (a mask per row, then a blend per
// span) is most of a Scope frame. Same coverage: a vertical or horizontal line is [from, to) on its column or row, as
// LVGL's with raw ends; a slanted one shares each step between its two nearest pixels.
namespace openosc::plot {
class DirectLine {
public:
    // False when the layer has tasks waiting or another format: the caller draws with LVGL.
    bool begin(lv_layer_t *layer, const lv_draw_task_t *task, lv_color_t color) { // Within `task` when there is one, else at once.
        const auto &clip = task ? task->clip_area : layer->_clip_area;
        const auto *buffer = layer->draw_buf;
        if (!buffer || (!task && waiting(layer)) || buffer->header.cf != LV_COLOR_FORMAT_RGB565) return false;
        clip_ = {std::max(clip.x1, layer->buf_area.x1), std::max(clip.y1, layer->buf_area.y1),
                 std::min(clip.x2, layer->buf_area.x2), std::min(clip.y2, layer->buf_area.y2)};
        stride_ = int(buffer->header.stride / 2);
        origin_ = reinterpret_cast<uint16_t *>(buffer->data) - layer->buf_area.y1 * stride_ - layer->buf_area.x1;
        color_ = lv_color_to_u16(color);
        spread_ = (color_ | uint32_t(color_) << 16) & Fields;
        return true;
    }
    void draw(int x1, int y1, int x2, int y2) {
        if (std::max(y1, y2) < clip_.y1 || std::min(y1, y2) > clip_.y2 || std::max(x1, x2) < clip_.x1 || std::min(x1, x2) > clip_.x2) return;
        if (x1 == x2) {
            const int top = std::max(std::min(y1, y2), int(clip_.y1)), end = std::min(std::max(y1, y2), int(clip_.y2) + 1);
            uint16_t *p = origin_ + top * stride_ + x1;
            for (int y = top; y < end; ++y, p += stride_) *p = color_;
        } else if (y1 == y2) {
            const int left = std::max(std::min(x1, x2), int(clip_.x1)), end = std::min(std::max(x1, x2), int(clip_.x2) + 1);
            uint16_t *p = origin_ + y1 * stride_;
            for (int x = left; x < end; ++x) p[x] = color_;
        } else if (std::abs(y2 - y1) >= std::abs(x2 - x1)) {
            if (y1 > y2) { std::swap(x1, x2); std::swap(y1, y2); }
            const int32_t slope = (x2 - x1) * 65536 / (y2 - y1);
            const int top = std::max(y1, int(clip_.y1)), end = std::min(y2, int(clip_.y2));
            int32_t at = x1 * 65536 + slope * (top - y1);
            uint16_t *row = origin_ + top * stride_;
            for (int y = top; y <= end; ++y, row += stride_, at += slope) {
                const int x = at >> 16;
                const uint32_t share = uint32_t(at >> 11) & 31;
                if (x >= clip_.x1 && x <= clip_.x2) mix(row[x], 32 - share);
                if (share && x + 1 >= clip_.x1 && x + 1 <= clip_.x2) mix(row[x + 1], share);
            }
        } else {
            if (x1 > x2) { std::swap(x1, x2); std::swap(y1, y2); }
            const int32_t slope = (y2 - y1) * 65536 / (x2 - x1);
            const int left = std::max(x1, int(clip_.x1)), end = std::min(x2, int(clip_.x2));
            int32_t at = y1 * 65536 + slope * (left - x1);
            for (int x = left; x <= end; ++x, at += slope) {
                const int y = at >> 16;
                const uint32_t share = uint32_t(at >> 11) & 31;
                if (y >= clip_.y1 && y <= clip_.y2) mix(origin_[y * stride_ + x], 32 - share);
                if (share && y + 1 >= clip_.y1 && y + 1 <= clip_.y2) mix(origin_[(y + 1) * stride_ + x], share);
            }
        }
    }
private:
    static bool waiting(const lv_layer_t *layer) { // Done tasks stay listed until the layer is.
        for (const auto *task = layer->draw_task_head; task; task = task->next)
            if (task->state != LV_DRAW_TASK_STATE_FINISHED) return true;
        return false;
    }
    static constexpr uint32_t Fields = 0x07E0F81FU;
    void mix(uint16_t &pixel, uint32_t share) const { // share of 32
        if (share == 32) { pixel = color_; return; }
        const uint32_t under = (pixel | uint32_t(pixel) << 16) & Fields;
        const uint32_t out = (((spread_ - under) * share >> 5) + under) & Fields;
        pixel = uint16_t(out | out >> 16);
    }
    lv_area_t clip_{};
    uint16_t *origin_ = nullptr;
    int stride_ = 0;
    uint16_t color_ = 0;
    uint32_t spread_ = 0;
};
} // namespace openosc::plot
