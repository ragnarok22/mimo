#pragma once

#include "scenario.h"

namespace mimo::smoke {

inline void switch_voice(Scenario& s) {
  s.state(State::Idle, "selected provider connected");
  if (std::getenv("MIMO_TEST_RESTORE_PROVIDER")) {
    s.then([] { check(app.provider().id == ProviderId::Hermes, "restore preferred provider"); });
    return;
  }
  s.then([] {
    check(app.can_switch() && app.provider().id == ProviderId::Assist, "initial provider");
    app.navigate(Page::Info);
  });
  s.page(Page::Info);
  s.capture("provider-options");
  s.tap(233, 178);
  s.state(State::Idle, "new provider connected");
  s.then([] {
    check(app.provider().id == ProviderId::Hermes && !app.provider().wake, "new capabilities");
  });
  s.capture("provider-selected");
}

inline void live_voice(Scenario& s, bool wake) {
  s.state(State::Idle, "boot with desktop voice");
  if (app.provider().id == ProviderId::Hermes) {
    s.then([] {
      check(std::string_view(app.provider().label()) == "Hermes", "Hermes provider label");
      check(!app.wake_enabled(), "Hermes wake unavailable");
    });
    s.key(SDLK_w);
    s.then([] { check(!app.watching(), "no Hermes background microphone"); });
  }
  if (wake) {
    s.then([] { check(!app.wake_enabled(), "desktop opt-in"); });
    s.key(SDLK_w);
    s.then([] { app.navigate(Page::Info); });
    s.page(Page::Info);
    s.until([] { return app.watching(); }, "wake watch starts");
    s.capture("wake-word");
  } else {
    s.key(SDLK_9);
    s.then([] { check(app.state() == State::Idle, "preview disabled during live use"); });
    s.tap(233, 233);
  }

  s.until([] { return app.state() == State::Listening && app.page() == Page::Face; },
          "listening on the face");
  if (!wake)
    s.state(State::Thinking, "voice activity ended");
  s.state(State::Speaking, "speech starts");
  if (wake) {
    s.until([] { return app.watching(); }, "rearm after playback");
    s.key(SDLK_w);
    s.then([] { check(!app.watching() && !app.wake_enabled(), "stop background microphone"); });
    s.wait(350);
    return;
  }

  s.state(State::Idle, "speech completes");
  s.then([] {
    check(app.metrics.completed == 1 && app.metrics.elapsed.has_value() &&
              app.metrics.between(Mark::SpeechEnd, Mark::Audio).has_value(),
          "live voice stages");
  });
  s.then([] { check(app.conversation.open(), "conversation available"); });
  s.capture("conversation");
  s.tap(233, 410);
  s.then([] {
    check(!app.conversation.open() && app.state() == State::Idle, "end without recording");
  });
  s.key(SDLK_SPACE);
  s.state(State::Speaking, "second reply");
  s.key(SDLK_SPACE);
  s.then([] { check(app.state() == State::Idle, "cancel live speech"); });
  s.wait(350);
  s.then([] { check(app.state() == State::Idle, "ignore stale playback"); });
}

} // namespace mimo::smoke
