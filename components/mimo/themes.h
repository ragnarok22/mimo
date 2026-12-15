#pragma once

#include "appearance.h"
#include "face.h"

namespace mimo {

// All three renderers consume the same interpolated pose. Never branch on a raw
// voice event here, even when drawing an error, a mute or a thinking indicator.
struct Palette {
  lv_color_t top, base, ink;
  int opacity;
  Palette(int hue, const Expression& pose)
      : top(lv_color_mix(lv_color_hex(0xffbe91), lv_color_hsv_to_rgb((hue + 350) % 360, 38, 100),
                         pose.warmth * 255)),
        base(lv_color_mix(lv_color_hex(0xff4260), lv_color_hsv_to_rgb((hue + 8) % 360, 89, 98),
                          pose.warmth * 255)),
        ink(lv_color_mix(top, base, 150)), opacity(std::lround(255 * pose.light)) {}
};

inline void draw_orb(const Paint& p, const Animation& a, Palette c) {
  const auto& f = a.frame;
  const int x = 233 + std::lround(f.x * 0.35f);
  const int y = 222 + std::lround(f.y * 0.35f);
  const int r = std::lround(56 + f.width * 0.42f + f.open * 0.38f);
  const int light = c.opacity;
  const auto blue = lv_color_mix(lv_color_hex(0x3327ff), c.base, 148);
  const auto body = lv_color_mix(lv_color_hex(0x484f63), blue, a.sealed * 230);
  const auto shade = lv_color_darken(body, 174);
  const int drift = a.drift();
  // A shaded sphere and moving rim lights, bounded to the animated region.
  p.pill(x, y, 2 * r, 2 * r, body, light, 38, &shade);
  p.pill(x, y - 1, 2 * r - 5, 2 * r - 5, c.ink, light * 0.40f, 0, &shade);
  const auto glint = lv_color_lighten(c.top, 140);
  for (int i = 0; i < 9; ++i) {
    const int d = r * 3 / 2 - i * 10;
    p.pill(x - r / 5 + drift, y - r / 5, d, d, glint, light * (0.115f + i * 0.015f), 0, &body);
  }
  const auto violet = lv_color_mix(lv_color_hex(0xb585ff), c.ink, 145);
  for (int i = 0; i < 6; i++) {
    int diameter = r - i * 9;
    p.pill(x + r / 3 - drift, y + r / 4, diameter, diameter, violet, light * 0.14f, 0, &body);
  }
  p.arc(x, y, r + 3, 225 + drift, 286 + drift, 7, c.top, light * 0.18f);
  p.arc(x, y, r - 4, 30 + drift, 90 + drift, 8, c.base, light * 0.36f);
  p.arc(x, y, r, 200 + drift, 285 + drift, 3, glint, light * 0.86f);
  p.arc(x, y, r, 22 + drift, 112 + drift, 4, c.top, light * 0.9f);
  p.arc(x, y, r - 9, 34 - drift, 90 - drift, 3, c.ink, light * 0.48f);
  const float focus = std::clamp((f.width - 64) / 10, 0.0f, 1.0f);
  if (focus > 0)
    p.arc(x, y, r + 11 + drift / 2, 0, 360, 2, c.top, light * focus * 0.8f);
  if (a.dots > 0) {
    const int start = std::lround(a.wave * 57.296f);
    p.arc(x, y, r + 15, 0, 360, 2, c.ink, light * a.dots * 0.35f);
    p.arc(x, y, r + 15, start, start + 64, 4, glint, light * a.dots);
  }
  if (a.sealed + a.cross > 0)
    p.line(x - 17, y + 17, x + 17, y - 17, 6, glint, light * (a.sealed + a.cross));
  if (a.cross > 0)
    p.line(x - 17, y - 17, x + 17, y + 17, 6, glint, light * a.cross);
}

inline void draw_pixy(const Paint& p, const Animation& a, Palette c) {
  const auto& f = a.frame;
  const int x = 233 + std::lround(f.x), y = 193 + std::lround(f.y);
  auto block = [&](int cx, int cy, int w, int h, lv_color_t color, float alpha = 1) {
    p.pill(cx, cy, w, h, color, c.opacity * alpha, 0, nullptr, 0);
  };
  for (int side : {-1, 1}) {
    const int ex = x + side * 80, ey = y - std::lround(side * f.tilt * 0.4f);
    const int w = std::max(2, int(std::lround(f.width / 10))) * 10;
    const int h = std::max(1, int(std::lround((f.height + side * f.tilt) / 10))) * 10;
    const float visible = 1 - a.cross;
    block(ex, ey, std::max(10, w - 20), h, c.base, visible);
    block(ex, ey, w, h - 20, c.ink, visible);
    if (h >= 50 && w >= 40)
      block(ex - w / 2 + 18, ey - h / 2 + 18, 14, 14, lv_color_white(), visible);
    if (a.cross > 0)
      for (int i = -2; i <= 2; ++i)
        for (int sign : {-1, 1})
          block(ex + i * 11, ey + i * 11 * sign, 11, 11, c.top, a.cross);
    for (int j : {-1, 1})
      block(ex + side * 26 + j * 10, ey + 68, 13, 9, c.base, 0.62f);
  }
  const int my = 291 + std::lround(f.y * 0.6f);
  for (int i = -3; i <= 3; i++) {
    const int step = std::lround((0.5f - i * i / 9.0f) * f.smile / 8) * 8;
    int w = std::max(4, int(std::lround(f.mouth / 6)));
    block(x + i * w, my + step, w, 10 + std::lround(f.open * (9 - i * i) / 9), c.top, 1 - a.dots);
  }
  if (a.dots > 0)
    for (int i = -1; i <= 1; ++i)
      block(x + 24 * i, my - std::lround(9 * std::sin(a.wave - i * 1.3f) * a.intensity), 12, 12,
            c.top, a.dots);
  if (a.sealed > 0)
    for (int i = -2; i <= 2; ++i)
      block(x + i * 8, my - i * 8, 8, 8, c.base, a.sealed);
}

inline void draw_theme(const Paint& p, const Animation& a, const Appearance& style) {
  const Palette palette(style.hue(), a.frame);
  switch (style.theme) {
  case Theme::Mimo:
    draw_face(p, a, palette.top, palette.base);
    break;
  case Theme::Kodor:
    draw_orb(p, a, palette);
    break;
  case Theme::Pixy:
    draw_pixy(p, a, palette);
    break;
  }
}

} // namespace mimo
