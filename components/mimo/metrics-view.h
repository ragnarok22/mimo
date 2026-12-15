#pragma once

#include "metrics.h"
#include "paint.h"
#include <cstdio>

namespace mimo {

struct MetricsView {
  static void draw(const Paint& p, const Metrics& m, Locale t) {
    const auto ink = lv_color_hex(0xe5f7fc), accent = lv_color_hex(0x63f1eb),
               muted = lv_color_hex(0x95b2c1);
    const auto* small = &lv_font_montserrat_16;
    p.line(130, 55, 121, 64, 4, accent);
    p.line(121, 64, 130, 73, 4, accent);
    p.text(137, 64, 192, t("Metrics", "Métricas"), ink, &lv_font_montserrat_28);
    int y = 109;
    char text[96];
    auto row = [&](const char* title, Metrics::Duration value, const char* unit = "ms") {
      if (value)
        std::snprintf(text, sizeof(text), "%u %s", unsigned(*value), unit);
      else
        std::snprintf(text, sizeof(text), "--");
      p.text(85, y, 170, title, muted, small, LV_TEXT_ALIGN_LEFT);
      p.text(251, y, 128, text, accent, small, LV_TEXT_ALIGN_RIGHT);
      y += 29;
    };
    row(t("Recognition", "Reconocimiento"), m.between(Mark::SpeechEnd, Mark::Recognized));
    row(t("Agent", "Agente"), m.between(Mark::Intent, Mark::Answer));
    row(t("Synthesis", "Síntesis"), m.between(Mark::Synthesis, Mark::Synthesized));
    row(t("First audio", "Primer audio"), m.between(Mark::SpeechEnd, Mark::Audio));
    row(t("Full turn", "Turno completo"), m.elapsed);
    row(t("Face rendering", "Animación"), m.fps, "fps");
#ifdef USE_ESP32
    row(t("Free heap", "Memoria libre"), m.memory_kib, "KiB");
#else
    row(t("Peak RAM", "RAM máxima"), m.memory_kib, "KiB");
#endif
    std::snprintf(text, sizeof(text),
                  t("%u done   %u stopped   %u errors", "%u OK   %u cancel.   %u errores"),
                  unsigned(m.completed), unsigned(m.cancelled), unsigned(m.errors));
    p.text(56, 337, 354, text, ink, small);
    std::snprintf(text, sizeof(text), t("%u drops   %u reconnects", "%u cortes   %u reconexiones"),
                  unsigned(m.drops), unsigned(m.reconnects));
    p.text(76, 371, 314, text, muted, small);
  }
};
} // namespace mimo
