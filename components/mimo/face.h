#pragma once

#include "animation.h"
#include "paint.h"

namespace mimo {

inline void draw_face(const Paint& p, const Animation& animation) {
  const auto& f = animation.frame;
  const int cx = 233 + std::lround(f.x);
  const int cy = 196 + std::lround(f.y);
  const auto top = lv_color_mix(lv_color_hex(0xffbe91), lv_color_hex(0x9ffff3), f.warmth * 255);
  const auto base = lv_color_mix(lv_color_hex(0xff4260), lv_color_hex(0x1cdbfa), f.warmth * 255);
  const auto ink = lv_color_mix(top, base, 150);
  const int opacity = std::lround(255 * f.light);
  for (int side : {-1, 1}) {
    const int x = cx + 83 * side;
    const int y = cy - std::lround(side * f.tilt * 0.4f);
    const int h = std::max(8, int(std::lround(f.height + side * f.tilt)));
    p.pill(x, y, std::lround(f.width), h, top, opacity * (1 - animation.cross), 25, &base);
    if (animation.cross > 0) {
      const int size = 23 * animation.cross;
      for (int sign : {-1, 1})
        p.line(x - size, y - sign * size, x + size, y + sign * size, 14, ink,
               opacity * animation.cross);
    }
  }

  const int x = 233 + std::lround(f.x * 0.6f);
  const int y = 291 + std::lround(f.y * 0.6f);
  const int width = std::lround(f.mouth);
  const int alpha = opacity * (1 - animation.dots);
  const int sag = std::lround(std::abs(f.smile));
  // Crossfade the two mouth shapes instead of switching at the first syllable.
  const float curve =
      std::clamp((std::abs(f.smile) - 2) / 5, 0.0f, 1.0f) * std::clamp(1 - f.open / 7, 0.0f, 1.0f);
  if (sag >= 2 && curve > 0) {
    // Solve the circle through the endpoints and the lowest point of the smile.
    const int radius = (width * width / 4 + sag * sag) / (2 * sag);
    const int angle = std::lround(2 * std::atan2(2 * sag, width) * 57.296f);
    const int sign = f.smile > 0 ? 1 : -1;
    const int mid = sign > 0 ? 90 : 270;
    p.arc(x, y - sign * (radius - sag / 2), radius + 6, mid - angle, mid + angle, 12, ink,
          alpha * curve);
  }
  p.pill(x, y, width + 8, 11 + std::lround(f.open), ink, alpha * (1 - curve), 10, &base);
  if (animation.sealed > 0)
    p.line(x - 7, y + 13, x + 7, y - 13, 6, ink, opacity * animation.sealed);
  if (animation.dots > 0) {
    for (int i = -1; i <= 1; ++i) {
      float lift = std::sin(animation.wave - i * 1.3f) * animation.intensity;
      p.pill(x + 22 * i, y - std::lround(lift * 7), 12, 12, ink,
             opacity * animation.dots * (0.75f + 0.25f * lift));
    }
  }
}

} // namespace mimo
