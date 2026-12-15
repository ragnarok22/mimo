#pragma once

#include "paint.h"
#include "standby.h"
#include <cmath>

namespace mimo {

struct StandbyView {
  static void draw(const Paint& p, const Standby& s, Dial dial, lv_color_t accent, Locale t,
                   bool online, bool muted) {
    const int x = 233 + s.dx(), y = 201 + s.dy();
    const auto& time = s.clock;
    const auto ink = lv_color_hex(0xc5d5df), dim = lv_color_hex(0x8495a1);
    const auto* small = &lv_font_montserrat_16;
    char text[96]{};
    if (time.valid()) {
      const char* months[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                              "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
      const char* meses[] = {"ENE", "FEB", "MAR", "ABR", "MAY", "JUN",
                             "JUL", "AGO", "SEP", "OCT", "NOV", "DIC"};
      std::snprintf(text, sizeof(text), "%02d   %s", time.day,
                    (t.language == Language::Spanish ? meses : months)[time.month - 1]);
      p.text(x - 96, y - 109, 192, text, accent, small);
    }
    if (!time.valid()) {
      p.text(x - 150, y - 8, 300, t("Waiting for time", "Esperando hora"), dim);
    } else if (dial == Dial::Analog) {
      auto hand = [&](float minutes, int start, int end, int width, lv_color_t color) {
        const float angle = minutes * 0.104719755f;
        const float a = std::sin(angle), b = -std::cos(angle);
        p.line(x + std::lround(a * start), y + std::lround(b * start), x + std::lround(a * end),
               y + std::lround(b * end), width, color);
      };
      for (int i = 0; i < 60; i += 5)
        hand(i, i % 15 ? 72 : 67, 77, i % 15 ? 3 : 4, dim);
      hand((time.hour % 12) * 5 + time.minute / 12.0f, -6, 39, 8, ink);
      hand(time.minute, -11, 59, 4, accent);
      p.pill(x, y, 11, 11, accent);
    } else {
      std::snprintf(text, sizeof(text), "%02d:%02d", time.hour, time.minute);
      p.text(x - 147, y, 294, text, ink, &lv_font_montserrat_48);
      p.pill(x, y + 52, 182, 3, lv_color_hex(0x192832));
      p.pill(x - 91 + time.minute * 3 / 2, y + 52, 2 + time.minute * 3, 3, accent);
    }
    if (s.ringing) {
      p.text(x - 150, y + 111, 300, t("Time's up", "Se acabó el tiempo"), accent);
    } else if (s.timer.count) {
      const auto remaining = s.timer.remaining;
      std::snprintf(text, sizeof(text), "%s  %02u:%02u", t("Timer", "Temporizador"), remaining / 60,
                    remaining % 60);
      p.text(x - 160, y + 111, 320, text, accent);
      p.arc(x, 233 + s.dy(), 190, 0, 360, 3, lv_color_hex(0x152429));
      p.arc(x, 233 + s.dy(), 190, 270,
            270 + std::max(1U, static_cast<unsigned>(360ULL * remaining / s.timer.total)), 4,
            accent);
    } else {
      p.text(x - 145, y + 111, 290, muted ? t("Mic muted", "En silencio") : t.connection(online),
             dim, small);
    }
    if (!s.detail(t, text, sizeof(text)).empty())
      p.text(x - 160, y + 150, 320, text, ink, small);
  }
};

} // namespace mimo
