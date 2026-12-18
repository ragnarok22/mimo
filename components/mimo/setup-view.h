#pragma once

#include "paint.h"
#include "setup-input.h"

namespace mimo {

struct SetupView {
  static void update_qr(lv_obj_t* qr, Onboarding& setup) {
#if LV_USE_QRCODE
    if (!qr)
      return;
    if (setup.scanning()) {
      // Both fields are restricted to ASCII letters, digits and hyphens.
      char payload[96];
      std::snprintf(payload, sizeof(payload), "WIFI:T:WPA;S:%s;P:%s;;", setup.wifi.network,
                    setup.wifi.passphrase.c_str());
      lv_qrcode_set_quiet_zone(qr, true);
      if (lv_qrcode_update(qr, payload, std::strlen(payload)) != LV_RESULT_OK)
        setup.step = Step::Help;
    }
    lv_obj_set_hidden(qr, !setup.scanning());
#endif
  }

  static void draw(const Paint& p, const Onboarding& setup, const SetupInput& input, uint32_t now,
                   Locale t) {
    const auto ink = lv_color_hex(0xf1faff), dim = lv_color_hex(0xa9c4cc);
    const auto aqua = lv_color_hex(0x6bf4e6), coral = lv_color_hex(0xffaa8b);
    const auto base = lv_color_hex(0x1cdbfa), dark = lv_color_hex(0x07171e);
    const auto* title = &lv_font_montserrat_28;
    const auto* small = &lv_font_montserrat_16;
    const auto step = setup.step;
    const bool scan = setup.scanning();
    const int eye_y = scan ? 49 : 78;
    const int height = now % 3860 < 120 ? 5 : (scan ? 24 : 40);
    for (int side : {-1, 1})
      p.pill(233 + side * (scan ? 19 : 31), eye_y, scan ? 14 : 23, height, aqua, 255, 10, &base);

    auto heading = [&](const char* text) { p.text(35, 143, 396, text, ink, title); };
    auto line = [&](int y, const char* text) { p.text(33, y, 400, text, dim); };
    auto button = [&](const char* text) {
      p.pill(233, 363, 222, 58, aqua);
      p.text(122, 363, 222, text, dark);
    };
    if (scan) {
      p.text(65, 87, 336,
             step == Step::Retry ? t("Try Wi-Fi again", "Vuelve a intentar")
                                 : t("Hi, I'm Mimo", "Hola, soy Mimo"),
             step == Step::Retry ? coral : ink, title);
      p.text(56, 376, 354, t("Scan to set up Wi-Fi", "Escanea para configurar"), ink);
      p.text(118, 408, 144, t("Need help?", "¿Ayuda?"), aqua, small);
      p.language_button(300, 408, t);
    } else if (step == Step::Help) {
      heading(t("Join my network", "Conéctate a mi red"));
      p.text(27, 202, 412, setup.wifi.network, aqua, title);
      p.text(21, 244, 424, setup.wifi.passphrase.c_str(), ink);
      line(287, t("Open http://192.168.4.1", "Abre http://192.168.4.1"));
      button(t("Back to QR", "Volver al QR"));
    } else if (step == Step::Choose) {
      heading(t("Voice provider", "Proveedor de voz"));
      line(181, setup.demo ? t("Preview only", "Solo simulación")
                           : t("Choose a profile", "Elige un perfil"));
      for (unsigned i = 0; i < ProviderOptions::order.size(); ++i) {
        const auto id = ProviderOptions::order[i];
        if (!setup.profiles.contains(id))
          continue;
        const int y = Onboarding::row(i);
        p.pill(233, y, 310, 58, lv_color_hex(0x132831));
        p.text(78, y, 310, setup.profiles.resolve(id).label(), aqua);
      }
    } else if (step == Step::Link && setup.profiles.available) {
      heading(setup.profiles.resolve(setup.selected).label());
      if (setup.demo)
        line(217, setup.selected == ProviderId::Assist
                      ? t("Press A to connect", "Pulsa A para conectar")
                      : t("Press H to connect", "Pulsa H para conectar"));
      else {
        line(210, t("Waiting for connection", "Esperando conexión"));
        line(249, t("Check your profile", "Comprueba tu perfil"));
      }
      button(t("Choose again", "Volver a elegir"));
    } else if (step == Step::Link && setup.selected == ProviderId::Hermes) {
      heading("Hermes");
      line(210, t("Waiting for time and server", "Esperando hora y servidor"));
      line(249, t("Check your profile", "Comprueba tu perfil"));
      p.text(80, 375, 306, t("Start over", "Empezar de nuevo"), coral);
    } else if (step == Step::Link) {
      heading(t("Wi-Fi connected", "Wi-Fi conectado"));
      line(183, t("Home Assistant > Settings", "Home Assistant > Ajustes"));
      line(213, t("Devices & services", "Dispositivos y servicios"));
      line(243, t("Add ESPHome", "Añade ESPHome"));
      p.text(30, 283, 406, setup.wifi.device.c_str(), aqua, title);
      p.text(30, 318, 406, setup.address, dim, small);
      p.text(80, 375, 306, t("Start over", "Empezar de nuevo"), coral);
    } else if (step == Step::Ready) {
      heading(t("We're connected!", "¡Ya estamos!"));
      line(209, t("Tap my face and ask", "Toca mi cara y pregunta"));
      p.text(20, 256, 426, t("What time is it?", "¿Qué hora es?"), aqua, title);
      button(t("Let's go", "Empezar"));
    } else if (step == Step::Expired) {
      heading(t("Setup paused", "Ajustes en pausa"));
      line(210, t("Restart Mimo to open", "Reinicia Mimo para"));
      line(244, t("a new setup window.", "volver a configurar."));
      button(t("Restart", "Reiniciar"));
    } else if (step == Step::Reset) {
      heading(t("Reset Mimo?", "¿Restablecer Mimo?"));
      line(190, t("Erase Wi-Fi, pairing and", "Se borrarán el Wi-Fi,"));
      line(221, t("all device settings.", "el vínculo y los ajustes."));
      p.pill(233, 293, 258, 58, lv_color_hex(0x341c22));
      p.text(104, 293, 258, t("Hold 3s to erase", "Pulsa 3 s para borrar"), coral);
      button(t("Cancel", "Cancelar"));
      if (input.holding())
        p.pill(233, 318, input.progress(now), 4, lv_color_hex(0xff9980));
    } else {
      heading(step == Step::Joining ? t("Joining Wi-Fi", "Conectando al Wi-Fi")
                                    : t("Connecting", "Conectando"));
      line(223, step == Step::Joining ? t("Checking your network", "Comprobando tu red")
                                      : t("Just a moment", "Un momento"));
      for (int i = 0; i < 3; ++i)
        p.pill(201 + i * 32, 299, 12, 12, aqua, int(now / 360 % 3) == i ? 255 : 80);
    }
  }
};

} // namespace mimo
