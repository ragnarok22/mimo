#pragma once

#include "language.h"
#include <cmath>
#include <cstring>
#include <lvgl.h>

namespace mimo {

// Coordinates are in panel pixels. LVGL owns the draw queue, clipping and antialiasing.
class Paint {
public:
  Paint(lv_layer_t* layer, int offset) : layer_(layer), offset_(offset) {}

  // Copy the descriptors, keeping LVGL's built-in fonts immutable.
  static void set_fallbacks(const lv_font_t* small, const lv_font_t* body, const lv_font_t* title) {
    small_ = lv_font_montserrat_16;
    body_ = *LV_FONT_DEFAULT;
    title_ = lv_font_montserrat_28;
    small_.fallback = small;
    body_.fallback = body;
    title_.fallback = title;
  }

  void language_button(int x, int y, Locale t) const {
    pill(x, y, 60, 38, lv_color_hex(0x132831));
    text(x - 30, y, 60, t("ES", "EN"), lv_color_hex(0x63f1eb), &lv_font_montserrat_16);
  }

  void pill(int x, int y, int w, int h, lv_color_t color, int opacity = 255, int glow = 0,
            const lv_color_t* bottom = nullptr, int radius = LV_RADIUS_CIRCLE) const {
    if (w <= 0 || h <= 0 || opacity <= 0)
      return;
    lv_area_t area = {x + offset_ - w / 2, y - h / 2, x + offset_ + (w - 1) / 2, y + (h - 1) / 2};
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.radius = radius;
    rect.bg_color = color;
    rect.bg_opa = opacity;
    if (bottom) {
      rect.bg_grad.dir = LV_GRAD_DIR_VER;
      rect.bg_grad.stops[0].color = color;
      rect.bg_grad.stops[1].color = *bottom;
      rect.bg_grad.stops[0].opa = rect.bg_grad.stops[1].opa = LV_OPA_COVER;
    }
    if (glow) {
      rect.shadow_width = glow;
      rect.shadow_color = bottom ? *bottom : color;
      rect.shadow_opa = opacity / 3;
    }
    lv_draw_rect(layer_, &rect, &area);
  }

  void line(int x1, int y1, int x2, int y2, int width, lv_color_t color, int opacity = 255) const {
    lv_draw_line_dsc_t stroke;
    lv_draw_line_dsc_init(&stroke);
    stroke.color = color;
    stroke.opa = opacity;
    stroke.width = width;
    stroke.round_start = stroke.round_end = 1;
    stroke.p1.x = x1 + offset_;
    stroke.p1.y = y1;
    stroke.p2.x = x2 + offset_;
    stroke.p2.y = y2;
    lv_draw_line(layer_, &stroke);
  }

  void arc(int x, int y, int radius, int start, int end, int width, lv_color_t color,
           int opacity = 255) const {
    lv_draw_arc_dsc_t curve;
    lv_draw_arc_dsc_init(&curve);
    curve.center = {x + offset_, y};
    curve.radius = radius;
    curve.start_angle = start;
    curve.end_angle = end;
    curve.width = width;
    curve.color = color;
    curve.opa = opacity;
    curve.rounded = true;
    lv_draw_arc(layer_, &curve);
  }

  void text(int x, int y, int width, const char* value, lv_color_t color,
            const lv_font_t* font = LV_FONT_DEFAULT,
            lv_text_align_t align = LV_TEXT_ALIGN_CENTER) const {
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.color = color;
    if (font == &lv_font_montserrat_48)
      label.font = font;
    else if (font == &lv_font_montserrat_16)
      label.font = &small_;
    else if (font == &lv_font_montserrat_28)
      label.font = &title_;
    else
      label.font = &body_;
    label.align = align;
    label.text = value;
    label.text_local = 1;
    label.text_length = std::strlen(value);
    const int top = y - lv_font_get_line_height(font) / 2;
    const lv_area_t area{x + offset_, top, x + offset_ + width - 1,
                         top + lv_font_get_line_height(font)};
    lv_draw_label(layer_, &label, &area);
  }

private:
  inline static lv_font_t small_{}, body_{}, title_{};
  lv_layer_t* layer_;
  int offset_;
};

} // namespace mimo
