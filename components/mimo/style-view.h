#pragma once

#include "controls.h"
#include "paint.h"
#include "standby.h"
#include <cstdio>

namespace mimo {

struct StyleView {
  static void draw(const Paint& p, const Appearance& style, const Settings& s, Dial dial,
                   Locale t) {
    constexpr auto left = Tracks::left, right = Tracks::right;
    constexpr auto hue_y = Tracks::hue_y, motion_y = Tracks::motion_y;
    const auto white = lv_color_hex(0xf1faff), cyan = lv_color_hex(0x63f1eb);
    const auto dark = lv_color_hex(0x132831);
    p.line(130, 56, 121, 65, 4, cyan);
    p.line(121, 65, 130, 74, 4, cyan);
    p.text(136, 65, 194, t("Style", "Estilo"), white, &lv_font_montserrat_28);
    const char* names[]{"Mimo", "Kodor", "Pixy"};
    for (int i = 0; i < 3; ++i) {
      int x = Tracks::theme_x(i);
      bool chosen = static_cast<int>(style.theme) == i;
      p.pill(x, 126, 101, 48, chosen ? cyan : dark);
      p.text(x - 50, 126, 100, names[i], chosen ? lv_color_black() : white);
    }
    for (int i = 0; i < 5; ++i) {
      int x = Tracks::swatch_x(i);
      if (style.selected == i)
        p.arc(x, 191, 26, 0, 360, 3, white);
      p.pill(x, 191, 38, 38, lv_color_hsv_to_rgb(style.hues[i] * 359 / 255, 74, 100));
    }
    for (int i = 0; i <= 26; ++i)
      p.pill(left + i * 11, hue_y, 12, 14, lv_color_hsv_to_rgb(i * 359 / 26, 78, 100), 255, 0,
             nullptr, i == 0 || i == 26 ? 6 : 0);
    int pos = left + (right - left) * style.hues[style.selected] / 255;
    p.pill(pos, hue_y, 26, 26, white);
    p.pill(pos, hue_y, 18, 18, lv_color_hsv_to_rgb(style.hue(), 78, 100));
    char percent[6];
    std::snprintf(percent, sizeof(percent), "%u%%", unsigned(s.motion));
    p.text(left, 294, 195, t("Motion", "Intensidad"), white, LV_FONT_DEFAULT, LV_TEXT_ALIGN_LEFT);
    p.text(right - 78, 294, 78, percent, cyan, LV_FONT_DEFAULT, LV_TEXT_ALIGN_RIGHT);
    pos = left + (right - left) * s.motion / 100;
    p.pill(233, motion_y, right - left + 10, 10, dark);
    p.pill((pos + left) / 2, motion_y, pos - left + 10, 10, cyan);
    p.pill(pos, motion_y, 23, 23, white);
    char mode[64];
    std::snprintf(mode, sizeof(mode), "%s   %s", t("Standby", "Reposo"), Standby::label(dial, t));
    p.pill(233, 387, 244, 45, dark);
    p.text(111, 387, 244, mode, cyan, &lv_font_montserrat_16);
  }
};
} // namespace mimo
