#pragma once

#include "controls.h"
#include "paint.h"
#include <cstdio>

namespace mimo {

struct DeviceInfo {
  const char* device;
  const char* provider;
  bool can_switch, can_reset, wake_available, wake_enabled;
};

struct SettingsView {
  static void draw(const Paint& p, Page page, const Settings& settings, bool online,
                   const DeviceInfo& info, Slider dragging, Locale t) {
    constexpr auto left = Tracks::left, right = Tracks::right;
    const auto white = lv_color_hex(0xf1faff);
    const auto cyan = lv_color_hex(0x63f1eb);
    const auto muted = lv_color_hex(0x95b2c1);
    const auto surface = lv_color_hex(0x132831);
    const auto status = online ? cyan : lv_color_hex(0xffaa83);
    const auto* small = &lv_font_montserrat_16;
    const auto* title = &lv_font_montserrat_28;

    p.line(130, 56, 121, 65, 4, cyan);
    p.line(121, 65, 130, 74, 4, cyan);
    p.text(138, 65, 190, page == Page::Info ? t("Device", "Dispositivo") : t("Settings", "Ajustes"),
           white, title);
    if (page == Page::Info) {
      const auto [device, provider, can_switch, can_reset, wake_available, wake_enabled] = info;
      p.pill(158, 112, 138, 40, surface);
      p.text(89, 112, 138, t("Metrics", "Métricas"), cyan);
      p.pill(308, 112, 138, 40, surface);
      p.text(239, 112, 138, t("Clock", "Reloj"), cyan);
      if (can_switch) {
        p.pill(233, 178, 302, 46, surface);
        p.text(92, 178, 282, provider, cyan);
        p.text(90, 178, 28, "<", cyan);
        p.text(348, 178, 28, ">", cyan);
      } else {
        p.text(48, 150, 370, device ? device : t("Desktop simulator", "Simulador"), white, small);
        p.text(48, 178, 370, provider ? provider : t("Simulated voice", "Voz simulada"), white);
      }
      p.text(60, can_switch ? 214 : 206, 346, t.connection(online), status, small);
      if (wake_available) {
        p.pill(233, 253, 302, 50, surface);
        p.text(82, 253, 302,
               wake_enabled ? t("Wake word on", "Activación por voz (sí)")
                            : t("Wake word off", "Activación por voz (no)"),
               wake_enabled ? cyan : white);
        p.text(46, 301, 374, t("Streams mic audio while waiting", "Envía audio mientras espera"),
               muted, small);
      }
      p.pill(233, 366, 172, 56, surface);
      p.text(147, 366, 172, can_reset ? t("Reset", "Restablecer") : t("Back", "Volver"),
             can_reset ? lv_color_hex(0xffaa83) : cyan);
      return;
    }

    p.language_button(347, 65, t);
    const char* labels[] = {t("Volume", "Volumen"), t("Brightness", "Brillo")};
    const int values[] = {settings.volume, settings.brightness};
    for (int i = 0; i < 2; ++i) {
      const int y = Tracks::row(i);
      const int pos = left + (right - left) * values[i] / 100;
      char percent[6];
      std::snprintf(percent, sizeof(percent), "%d%%", values[i]);
      p.text(left, y - 29, 200, labels[i], white, LV_FONT_DEFAULT, LV_TEXT_ALIGN_LEFT);
      p.text(right - 78, y - 29, 78, percent, cyan, LV_FONT_DEFAULT, LV_TEXT_ALIGN_RIGHT);
      p.pill(233, y, right - left + 10, 10, lv_color_hex(0x20313c));
      p.pill((pos + left) / 2, y, pos - left + 10, 10, cyan);
      if (dragging == (i == 0 ? Slider::Volume : Slider::Brightness))
        p.pill(pos, y, 40, 40, cyan, 80);
      p.pill(pos, y, 23, 23, white);
    }

    p.pill(233, 268, 302, 52, surface);
    for (int i = 0; i < 3; ++i)
      p.pill(124 + 14 * i, 268, 16, 16, lv_color_hsv_to_rgb(177 + i * 55, 70, 100));
    p.text(158, 268, 174, t("Face & color", "Cara y color"), white);
    p.line(348, 262, 354, 268, 3, cyan);
    p.line(354, 268, 348, 274, 3, cyan);

    const auto mic_color = settings.muted ? lv_color_hex(0xff997f) : cyan;
    p.pill(154, 340, 144, 58, surface);
    p.pill(312, 340, 144, 58, surface);
    p.pill(111, 336, 9, 17, mic_color);
    p.arc(111, 337, 11, 0, 180, 3, mic_color);
    p.line(111, 348, 111, 352, 3, mic_color);
    if (settings.muted)
      p.line(100, 349, 122, 328, 3, mic_color);
    p.text(124, 340, 94, settings.muted ? t("Muted", "Silencio") : t("Mic on", "Activo"),
           mic_color);
    p.pill(268, 340, 23, 23, cyan);
    p.pill(274, 335, 22, 22, surface);
    p.text(280, 340, 96, settings.time_label(t), white);

    p.pill(152, 400, 9, 9, status);
    p.text(158, 400, 150, t.connection(online), muted, small);
    p.line(312, 394, 318, 400, 3, muted);
    p.line(318, 400, 312, 406, 3, muted);
  }
};

} // namespace mimo
