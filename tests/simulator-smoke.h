#pragma once

#include "smoke/offline.h"
#include "smoke/setup.h"
#include "smoke/voice.h"

namespace mimo::smoke {

inline void run(esphome::sdl::Sdl* display) {
  if (std::getenv("MIMO_VERIFY_SETTINGS")) {
    const auto& settings = app.settings();
    check(app.language() == Language::Spanish, "restore display language");
    check(settings.volume > 80 && settings.brightness < 60 && settings.motion < 50 &&
              settings.timeout == 3 && settings.muted && app.state() == State::Muted,
          "restore settings and boot muted");
    check(app.style().theme == Theme::Pixy && app.style().selected == 3 &&
              app.style().hues[3] < 100,
          "restore theme and custom hue");
    check(app.tools.plan.alarms.armed(1) && app.tools.plan.alarms.minutes[1] == 481 &&
              !app.tools.plan.alarms.sound && !app.tools.plan.timers[0].pending(),
          "restore daily alarm and sound only");
    check(app.zone().quarters == -12, "restore UTC-03:00");
    check(app.dial() == Dial::Analog, "restore standby clock");
    ESP_LOGI("smoke", "Restart check passed");
    std::exit(0);
  }

  static Scenario scenario(display);
  if (std::getenv("MIMO_SETUP"))
    setup(scenario, std::getenv("MIMO_TEST_ES") != nullptr);
  else if (std::getenv("MIMO_ONBOARD")) {
    scenario.then([] { check(app.setup_step() == Step::Choose, "wait for explicit selection"); });
    scenario.tap(233, 316);
    scenario.until([] { return app.setup_step() == Step::Ready; }, "Hermes authenticated");
    scenario.tap(233, 363);
    scenario.then([] {
      check(app.setup_step() == Step::Off && app.provider().id == ProviderId::Hermes &&
                app.state() == State::Idle && !app.watching(),
            "complete without capture");
    });
  } else if (std::getenv("MIMO_TEST_SWITCH"))
    switch_voice(scenario);
  else if (std::getenv("MIMO_VOICE_FD"))
    live_voice(scenario, std::getenv("MIMO_TEST_WAKE") != nullptr);
  else
    offline(scenario);
  scenario.run();
}

} // namespace mimo::smoke
