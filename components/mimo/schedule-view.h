#pragma once

#include "paint.h"
#include "schedule-editor.h"
#include <cstdio>

namespace mimo {

struct ScheduleView {
  const Paint& p;
  Locale t;
  lv_color_t accent;
  const lv_color_t ink = lv_color_hex(0xf1faff), surface = lv_color_hex(0x132831);
  const lv_font_t* small = &lv_font_montserrat_16;

  void button(int x, int y, int width, const char* label, bool primary = false) const {
    p.pill(x, y, width, 52, primary ? accent : surface);
    p.text(x - width / 2, y, width, label, primary ? lv_color_black() : ink);
  }

  void alert(Notice item) const {
    char title[64];
    std::snprintf(title, sizeof(title), "%s %u",
                  item.alarm ? t("Alarm", "Alarma") : t("Timer", "Temporizador"), item.slot + 1);
    p.pill(233, 104, 18, 18, accent, 255, 24);
    p.text(50, 159, 366, title, ink, &lv_font_montserrat_28);
    if (item.alarm)
      button(233, 249, 250, t("Snooze 5 min", "Posponer 5 min"));
    else
      p.text(55, 228, 356, t("Time's up", "Se acabó el tiempo"), accent);
    button(233, 324, 250, t("Dismiss", "Cerrar"), true);
  }

  void draw(const Schedule& plan, const ScheduleEditor& editor, bool synced) const {
    const auto menu = editor.tool == Tool::Menu;
    const auto alarm = editor.tool == Tool::Alarm;
    p.line(130, 56, 121, 65, 4, accent);
    p.line(121, 65, 130, 74, 4, accent);
    p.text(133, 65, 200,
           menu    ? t("Clock", "Reloj")
           : alarm ? t("Alarms", "Alarmas")
                   : t("Timers", "Temporizadores"),
           ink,
           !menu && !alarm && t.language == Language::Spanish ? LV_FONT_DEFAULT
                                                              : &lv_font_montserrat_28);
    if (menu) {
      const char* items[] = {t("Time zone", "Zona horaria"), t("Timers", "Temporizadores"),
                             t("Daily alarms", "Alarmas diarias"),
                             plan.alarms.sound ? t("Sound on", "Sonido activo")
                                               : t("Sound off", "Sin sonido")};
      for (int i = 0; i < 4; ++i)
        button(233, ScheduleEditor::row(i), 278, items[i], i == 3 && plan.alarms.sound);
      return;
    }

    const auto slot = editor.slot;
    const auto& timer = plan.timers[slot];
    const bool pending = !alarm && timer.pending();
    char text[40];
    std::snprintf(text, sizeof(text), "%u  /  %u", slot + 1, unsigned(Schedule::slots));
    p.text(153, 116, 160, text, accent);
    for (int side : {-1, 1}) {
      const int x = 233 + side * 104;
      p.pill(x, 116, 64, 44, surface);
      p.text(x - 32, 116, 64, side == -1 ? "<" : ">", accent);
    }

    const unsigned value = pending ? timer.seconds() : editor.draft;
    if (alarm)
      std::snprintf(text, sizeof(text), "%02u:%02u", value / 60, value % 60);
    else
      std::snprintf(text, sizeof(text), "%02u:%02u:%02u", value / 3600, value / 60 % 60,
                    value % 60);
    p.text(53, 227, 360, text, ink, &lv_font_montserrat_48);
    if (pending) {
      p.text(80, 166, 306, timer.running() ? t("Running", "En curso") : t("Paused", "En pausa"),
             accent, small);
      p.pill(233, 279, 256, 5, surface);
      const int width = 256 * value / timer.total();
      p.pill(105 + width / 2, 279, width, 5, accent);
      button(159, 349, 138, timer.running() ? t("Pause", "Pausar") : t("Resume", "Reanudar"), true);
      button(307, 349, 138, t("Cancel", "Cancelar"));
      return;
    }
    for (unsigned i = 0; i < (alarm ? 2U : 3U); ++i) {
      const auto x = ScheduleEditor::field_x(alarm, i);
      for (int y : {170, 284}) {
        p.pill(x, y, 80, 44, surface);
        p.text(x - 40, y, 80, y == 170 ? "+" : "-", accent);
      }
    }
    if (!alarm) {
      button(233, 349, 270, t("Start", "Iniciar"), value > 0);
      return;
    }
    const bool armed = plan.alarms.armed(slot);
    button(159, 349, 138, armed ? t("Save", "Guardar") : t("Enable", "Activar"), true);
    button(307, 349, 138, armed ? t("Disable", "Desactivar") : t("Off", "Inactiva"));
    const char* status = t("Daily", "Cada día");
    if (plan.snoozed(slot))
      status = t("Snoozed", "Pospuesta");
    else if (!synced)
      status = t("Waiting for time", "Esperando hora");
    else if (armed) {
      const auto minute = plan.alarms.minutes[slot];
      std::snprintf(text, sizeof(text), "%s %02d:%02d", status, minute / 60, minute % 60);
      status = text;
    }
    p.text(109, 397, 248, status, accent, small);
  }
};
} // namespace mimo
