#pragma once

#include "scenario.h"
#include "schedule.h"

namespace mimo::smoke {

inline void offline(Scenario& s) {
  s.state(State::Idle, "boot");
  s.capture("idle");
  s.drag(350, 120, 233);
  s.page(Page::Settings);
  s.then([] { check(app.state() == State::Idle, "swipe without start"); });
  s.capture("settings");
  s.drag(233, 335, 137);
  s.then(
      [] { check(app.settings().volume > 80 && app.page() == Page::Settings, "slider capture"); });
  s.tap(233, 400);
  s.page(Page::Info);
  s.capture("info");
  s.tap(308, 112);
  s.page(Page::Clock);
  s.tap(233, 143);
  for (int i = 0; i < 3; ++i)
    s.tap(104, 240);
  s.capture("clock-zone");
  s.tap(233, 370);
  schedule(s);
  s.tap(122, 65);
  s.page(Page::Info);
  s.then([] { check(app.zone().quarters == -12, "save UTC-03:00"); });
  s.drag(90, 360, 233);
  s.page(Page::Face);

  s.tap(233, 233);
  s.state(State::Listening, "tap to listen");
  s.wait(400);
  s.capture("listening");
  s.state(State::Thinking, "thinking");
  s.wait(400);
  s.capture("thinking");
  s.state(State::Speaking, "speech");
  s.wait(400);
  s.capture("speaking");
  s.tap(233, 233);
  s.then([] { check(app.state() == State::Idle && !voice.running(), "interruption"); });
  s.key(SDLK_6);
  s.state(State::Sleeping, "sleep shortcut");
  s.wait(550);
  s.capture("sleeping");
  s.tap(233, 233);
  s.then([] { check(app.state() == State::Idle && !voice.running(), "wake without start"); });
  auto preview = [&](int key, const char* name) {
    s.key(key);
    s.wait(600);
    s.capture(name);
  };
  preview(SDLK_7, "muted");
  preview(SDLK_8, "disconnected");
  preview(SDLK_9, "error");
  preview(SDLK_1, "booting");

  s.key(SDLK_TAB);
  s.page(Page::Settings);
  s.tap(250, 209);
  s.tap(213, 281);
  s.page(Page::Style);
  s.capture("style");
  s.tap(233, 126);
  s.tap(213, 326);
  s.then([] {
    check(app.style().theme == Theme::Kodor && app.settings().motion < 50, "orb and motion");
    app.preview(State::Listening);
  });
  s.wait(500);
  s.capture("kodor");
  s.then([] {
    app.preview(State::Idle);
    app.navigate(Page::Style);
  });
  s.page(Page::Style);
  s.tap(341, 126);
  s.tap(297, 191);
  s.drag(340, 168, 246);
  s.then([] {
    check(app.style().theme == Theme::Pixy && app.style().selected == 3 &&
              app.style().hues[3] < 100 && app.style().hues[0] == 127,
          "independent hue");
  });
  s.capture("custom");
  s.then([] { app.navigate(Page::Face); });
  s.page(Page::Face);
  s.capture("pixy");

  s.then([] { app.navigate(Page::Settings); });
  s.page(Page::Settings);
  s.tap(312, 340);
  s.tap(154, 340);
  s.state(State::Muted, "microphone toggle");
  s.tap(347, 65);
  s.then([] { check(app.language() == Language::Spanish, "change display language"); });
  s.capture("settings-es");
  s.then([] {
    app.use_provider({ProviderId::Assist, true});
    app.set_tailnet_ip("100.100.20.42");
    app.navigate(Page::Info);
  });
  s.page(Page::Info);
  s.then([] {
    check(std::string_view(app.device_label()) == "Tailscale 100.100.20.42",
          "show the tailnet address");
  });
  s.capture("tailscale");
  s.then([] {
    app.set_tailnet_ip("");
    check(app.device_label() == app.device, "clear stale address on disconnect");
    app.navigate(Page::Settings);
  });
  s.page(Page::Settings);
  s.then([] { app.navigate(Page::Style); });
  s.page(Page::Style);
  s.tap(233, 387);
  s.then([] {
    check(app.dial() == Dial::Analog, "toggle standby");
    app.standby.cards("07:30", "", "", lv_tick_get());
    app.tools.remote = {81, 125, 1};
    app.preview(State::Sleeping);
  });
  s.until([] { return app.standby.mix == 1 && !voice.running(); }, "sleep to analog clock");
  s.wait(80);
  s.capture("analog-es");
  s.then([] {
    app.tap();
    check(app.state() == State::Muted && !voice.running(), "wake respects mute");
    app.navigate(Page::Info);
  });
  s.page(Page::Info);
  s.tap(233, 112);
  s.page(Page::Metrics);
  s.then([] {
    check(app.metrics.cancelled == 1 && app.metrics.fps.has_value() &&
              app.metrics.memory_kib.has_value(),
          "local diagnostics");
  });
  s.capture("metrics-es");
  s.tap(121, 65);
  s.page(Page::Info);
}

} // namespace mimo::smoke
