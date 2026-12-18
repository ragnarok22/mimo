#pragma once
#include "clock-editor.h"
#include "paint.h"
#include <cstdio>

namespace mimo {

struct ClockView {
  static void draw(const Paint& p, Zone zone, Clock time, Locale t, lv_color_t accent) {
    const auto ink = lv_color_hex(0xf1faff), surface = lv_color_hex(0x132831);
    const auto* small = &lv_font_montserrat_16;
    p.line(130, 56, 121, 65, 4, accent);
    p.line(121, 65, 130, 74, 4, accent);
    p.text(133, 65, 200, t("Time zone", "Zona horaria"), ink, &lv_font_montserrat_28);
    char text[32] = "--:--";
    if (time.valid())
      std::snprintf(text, sizeof(text), "%02d:%02d", time.hour, time.minute);
    p.text(80, 128, 306, text, ink, &lv_font_montserrat_48);
    const int minutes = std::abs(zone.quarters) * 15;
    std::snprintf(text, sizeof(text), "UTC%c%02d:%02d", zone.quarters < 0 ? '-' : '+', minutes / 60,
                  minutes % 60);
    p.text(58, 179, 350, zone.fixed() ? text : t("Automatic", "Automática"), accent);

    const char* labels[] = {"-1 h", "-15 m", "+15 m", "+1 h"};
    for (int i = 0; i < 4; ++i) {
      const auto x = ClockEditor::center(i);
      p.pill(x, 240, 78, 52, surface);
      p.text(x - 39, 240, 78, labels[i], ink, small);
    }
    p.pill(233, 305, 236, 48, surface);
    p.text(115, 305, 236, t("Use automatic", "Usar automática"), ink);
    p.pill(233, 370, 216, 52, accent);
    p.text(125, 370, 216, t("Save", "Guardar"), lv_color_black());
  }
};
} // namespace mimo
