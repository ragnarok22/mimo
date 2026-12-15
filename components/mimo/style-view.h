#pragma once

#include "appearance.h"
#include "paint.h"
#include "settings.h"
#include "standby.h"
#include <algorithm>
#include <cstdio>

namespace mimo {

struct StyleView {
  static constexpr int left = 90, right = 376;
  static constexpr int hue_y = 246, motion_y = 326;

  static int slider_at(int x, int y) {
    if (x < left - 12 || x > right + 12)
      return -1;
    if (std::abs(y - hue_y) <= 24)
      return 3;
    return std::abs(y - motion_y) <= 24 ? 2 : -1;
  }

  static void select(Appearance& style, int x, int y) {
    for (int i = 0; i < 3; ++i)
      if (std::abs(x - 233 - (i - 1) * 108) <= 51 && std::abs(y - 126) <= 26)
        style.theme = static_cast<Theme>(i);
    for (int i = 0; i < 5; ++i)
      if (std::abs(x - 233 - (i - 2) * 64) <= 27 && std::abs(y - 191) <= 28)
        style.selected = i;
  }

  static void draw(const Paint& p, const Appearance& style, const Settings& s, Dial dial,
                   Locale t) {
    const auto white = lv_color_hex(0xf1faff), cyan = lv_color_hex(0x63f1eb);
    const auto dark = lv_color_hex(0x132831);
    p.line(130, 56, 121, 65, 4, cyan);
    p.line(121, 65, 130, 74, 4, cyan);
    p.text(136, 65, 194, t("Style", "Estilo"), white, &lv_font_montserrat_28);
    const char* names[]{"Mimo", "Kodor", "Pixy"};
    for (int i = 0; i < 3; ++i) {
      int x = 233 + (i - 1) * 108;
      bool chosen = static_cast<int>(style.theme) == i;
      p.pill(x, 126, 101, 48, chosen ? cyan : dark);
      p.text(x - 50, 126, 100, names[i], chosen ? lv_color_black() : white);
    }
    for (int i = 0; i < 5; ++i) {
      int x = 233 + (i - 2) * 64;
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
