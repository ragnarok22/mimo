#pragma once

#include "onboarding.h"
#include "paint.h"

namespace mimo {

struct SetupView {
  static void draw(const Paint& p, const Onboarding& setup, const char* password, uint32_t now) {
    const auto ink = lv_color_hex(0xf1faff), dim = lv_color_hex(0xa9c4cc);
    const auto aqua = lv_color_hex(0x6bf4e6), coral = lv_color_hex(0xffaa8b);
    const auto base = lv_color_hex(0x1cdbfa), dark = lv_color_hex(0x07171e);
    const auto* title = &lv_font_montserrat_28;
    const auto* small = &lv_font_montserrat_16;
    const auto step = setup.step;
    const auto& who = setup.identity;
    const bool scan = step == Step::Scan || step == Step::Retry;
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
      char welcome[32];
      std::snprintf(welcome, sizeof(welcome), "Hi, I'm %s", who.name);
      p.text(65, 87, 336, step == Step::Retry ? "Try Wi-Fi again" : welcome,
             step == Step::Retry ? coral : ink, title);
      p.text(56, 376, 354, "Scan to set up Wi-Fi", ink);
      p.text(113, 414, 240, "Need help?", aqua, small);
    } else if (step == Step::Help) {
      heading("Join my network");
      p.text(27, 202, 412, who.network, aqua, title);
      p.text(21, 244, 424, password, ink);
      line(287, "Open http://192.168.4.1");
      button("Back to QR");
    } else if (step == Step::Link) {
      heading("Wi-Fi connected");
      line(183, "Home Assistant > Settings");
      line(213, "Devices & services");
      line(243, "Add ESPHome");
      p.text(30, 283, 406, who.device, aqua, title);
      p.text(30, 318, 406, setup.address, dim, small);
      p.text(80, 375, 306, "Start over", coral);
    } else if (step == Step::Ready) {
      heading("We're connected!");
      line(209, "Tap my face and ask");
      p.text(20, 256, 426, "What time is it?", aqua, title);
      button("Let's go");
    } else if (step == Step::Expired) {
      heading("Setup paused");
      line(210, "Restart Mimo to open");
      line(244, "a new setup window.");
      button("Restart");
    } else if (step == Step::Reset) {
      heading("Reset Mimo?");
      line(190, "Erase Wi-Fi, pairing and");
      line(221, "all device settings.");
      p.pill(233, 293, 258, 58, lv_color_hex(0x341c22));
      p.text(104, 293, 258, "Hold 3s to erase", coral);
      button("Cancel");
    } else {
      heading(step == Step::Joining ? "Joining Wi-Fi" : "Connecting");
      line(223, step == Step::Joining ? "Checking your network" : "Just a moment");
      for (int i = 0; i < 3; ++i)
        p.pill(201 + i * 32, 299, 12, 12, aqua, int(now / 360 % 3) == i ? 255 : 80);
    }
  }
};

} // namespace mimo
