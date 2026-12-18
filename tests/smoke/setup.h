#pragma once

#include "scenario.h"

namespace mimo::smoke {

inline void setup(Scenario& s, bool spanish) {
  auto screen = [&](Step step, const char* name) {
    s.until([step] { return app.setup_step() == step; }, name);
    s.wait(80);
    s.capture(std::string("setup-") + name + (spanish ? "-es" : ""));
  };

  if (spanish)
    s.tap(300, 408);
  s.then([spanish] {
    check(app.language() == (spanish ? Language::Spanish : Language::English), "setup language");
  });
  screen(Step::Scan, "qr");
  s.key(SDLK_SPACE);
  s.key(SDLK_TAB);
  s.then([] { check(!voice.running() && app.page() == Page::Face, "block voice and settings"); });
  s.tap(230, 408);
  screen(Step::Help, "help");
  s.tap(233, 363);
  s.until([] { return app.setup_step() == Step::Scan; }, "return to QR");
  s.key(SDLK_j);
  screen(Step::Joining, "joining");
  s.key(SDLK_e);
  screen(Step::Retry, "retry");
  s.key(SDLK_w);
  screen(Step::Choose, "providers");
  s.tap(233, 316);
  screen(Step::Link, "link");
  s.key(SDLK_a);
  s.then([] { check(app.setup_step() == Step::Link, "ignore a different provider"); });
  s.tap(233, 363);
  s.until([] { return app.setup_step() == Step::Choose; }, "reselect");
  s.tap(233, 240);
  s.key(SDLK_t);
  screen(Step::Expired, "expired");
  s.tap(233, 363);
  s.until([] { return app.setup_step() == Step::Scan; }, "restart after timeout");
  s.key(SDLK_w);
  s.key(spanish ? SDLK_h : SDLK_a);
  screen(Step::Ready, "ready");
  s.tap(233, 363);
  s.then([] {
    check(app.setup_step() == Step::Off && app.state() == State::Idle && !voice.running(),
          "setup complete without opening mic");
    app.tap();
    check(voice.running(), "first conversation");
    app.tap();
    app.navigate(Page::Info);
  });
  s.page(Page::Info);
  s.capture(spanish ? "setup-info-es" : "setup-info");
  s.tap(233, 363);
  s.until([] { return app.setup_step() == Step::Reset; }, "reset from device settings");
  s.tap(233, 293, 220);
  s.then([] { check(app.setup_step() == Step::Reset, "short press cannot erase settings"); });
  s.tap(233, 363);
  s.until([] { return app.setup_step() == Step::Off; }, "cancel reset");
  s.tap(233, 363);
  screen(Step::Reset, "reset");
  s.tap(233, 293, 3350);
  s.then([] {
    check(app.setup_step() == Step::Scan && app.page() == Page::Face,
          "a continuous three-second hold restarts setup");
    ESP_LOGI("smoke", "Setup preview passed");
  });
}

} // namespace mimo::smoke
