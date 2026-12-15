#pragma once

#include "simulator/desktop.h"
#include <cstdlib>

namespace mimo::smoke {

inline void check(bool ok, const char* description) {
  if (!ok) {
    ESP_LOGE("smoke", "Failed: %s", description);
    std::exit(1);
  }
}

inline void mouse(Uint32 type, int x, int y) {
  // Display and other SDL objects may have been assigned IDs before the window.
  static Uint32 window = 1;
  while (window < 64 && !SDL_GetWindowFromID(window))
    ++window;
  check(window < 64, "SDL window");
  SDL_Event event{};
  event.type = type;
  if (type == SDL_MOUSEMOTION) {
    event.motion.windowID = window;
    event.motion.state = SDL_BUTTON_LMASK;
    event.motion.x = x;
    event.motion.y = y;
  } else {
    event.button.windowID = window;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.state = type == SDL_MOUSEBUTTONDOWN ? SDL_PRESSED : SDL_RELEASED;
    event.button.x = x;
    event.button.y = y;
  }
  check(SDL_PushEvent(&event) == 1, "queue mouse input");
}

inline void run_wake(esphome::sdl::Sdl* display) {
  lv_timer_create(
      [](lv_timer_t* timer) {
        static unsigned step = 0;
        static const auto start = lv_tick_get();
        check(lv_tick_get() - start < 14000, "wake integration timed out");
        auto* panel = static_cast<esphome::sdl::Sdl*>(lv_timer_get_user_data(timer));
        switch (step) {
        case 0:
          if (app.state() == State::Idle) {
            check(!app.wake_enabled(), "desktop opt-in");
            panel->process_key(SDLK_w, true);
            app.navigate(Page::Info);
            ++step;
          }
          break;
        case 1:
          if (lv_tick_get() - start > 750 && app.watching()) {
            check(panel->take_snapshot("wake-word"), "wake settings");
            ++step;
          }
          break;
        case 2:
          if (app.state() == State::Listening && app.page() == Page::Face)
            ++step;
          break;
        case 3:
          if (app.state() == State::Speaking)
            ++step;
          break;
        case 4:
          if (app.watching()) {
            panel->process_key(SDLK_w, true);
            check(!app.watching() && !app.wake_enabled(), "stop background microphone");
            ++step;
          }
          break;
        default:
          if (++step > 12)
            std::exit(0);
        }
      },
      50, display);
}

// dev-voice smoke uses the real SDL front end and a local, synthetic Assist server.
inline void run_voice(esphome::sdl::Sdl* display) {
  lv_timer_create(
      [](lv_timer_t* timer) {
        static int step = 0;
        static const auto start = lv_tick_get();
        check(lv_tick_get() - start < 14000, "live Assist turn timed out");
        auto* panel = static_cast<esphome::sdl::Sdl*>(lv_timer_get_user_data(timer));
        check(app.state() != State::Error, "live voice error");
        switch (step) {
        case 0:
          if (app.state() == State::Idle) {
            panel->process_key(SDLK_9, true);
            check(app.state() == State::Idle, "preview disabled during live use");
            mouse(SDL_MOUSEBUTTONDOWN, 233, 233);
            ++step;
          }
          break;
        case 1:
          mouse(SDL_MOUSEBUTTONUP, 233, 233);
          ++step;
          break;
        case 2:
          if (app.state() == State::Listening)
            ++step;
          break;
        case 3:
          if (app.state() == State::Thinking)
            ++step;
          break;
        case 4:
          if (app.state() == State::Speaking)
            ++step;
          break;
        case 5:
          if (app.state() == State::Idle) {
            check(app.metrics.completed == 1 && app.metrics.elapsed.has_value() &&
                      app.metrics.between(Mark::SpeechEnd, Mark::Audio).has_value(),
                  "live voice stages");
            panel->process_key(SDLK_SPACE, true);
            ++step;
          }
          break;
        case 6:
          if (app.state() == State::Speaking) {
            panel->process_key(SDLK_SPACE, true);
            check(app.state() == State::Idle, "cancel live speech");
            ++step;
          }
          break;
        default:
          check(app.state() == State::Idle, "ignore stale playback");
          if (++step > 16)
            std::exit(0);
        }
      },
      30, display);
}

inline void run_setup(esphome::sdl::Sdl* display) {
  lv_timer_create(
      [](lv_timer_t* timer) {
        static const bool spanish = std::getenv("MIMO_TEST_ES") != nullptr;
        static int step = spanish ? -3 : 0;
        auto* panel = static_cast<esphome::sdl::Sdl*>(lv_timer_get_user_data(timer));
        auto capture = [panel](const char* name) {
          const auto key = std::string(name) + (spanish ? "-es" : "");
          check(panel->take_snapshot(key.c_str()), name);
        };
        switch (step++) {
        case -3:
          mouse(SDL_MOUSEBUTTONDOWN, 300, 408);
          break;
        case -2:
          mouse(SDL_MOUSEBUTTONUP, 300, 408);
          break;
        case 0:
          check(app.language() == (spanish ? Language::Spanish : Language::English),
                "setup language");
          check(app.setup_step() == Step::Scan, "show Wi-Fi QR");
          capture("setup-qr");
          panel->process_key(SDLK_SPACE, true);
          panel->process_key(SDLK_TAB, true);
          check(!voice.running() && app.page() == Page::Face, "block voice and settings");
          mouse(SDL_MOUSEBUTTONDOWN, 230, 408);
          break;
        case 1:
          mouse(SDL_MOUSEBUTTONUP, 230, 408);
          break;
        case 3:
          check(app.setup_step() == Step::Help, "manual Wi-Fi fallback");
          capture("setup-help");
          mouse(SDL_MOUSEBUTTONDOWN, 233, 363);
          break;
        case 4:
          mouse(SDL_MOUSEBUTTONUP, 233, 363);
          break;
        case 6:
          check(app.setup_step() == Step::Scan, "return to QR");
          panel->process_key(SDLK_j, true);
          break;
        case 8:
          check(app.setup_step() == Step::Joining, "connecting");
          capture("setup-joining");
          panel->process_key(SDLK_e, true);
          break;
        case 10:
          check(app.setup_step() == Step::Retry, "rejected credentials");
          capture("setup-retry");
          panel->process_key(SDLK_w, true);
          break;
        case 12:
          check(app.setup_step() == Step::Link, "add in Home Assistant");
          capture("setup-link");
          mouse(SDL_MOUSEBUTTONDOWN, 233, 365);
          break;
        case 13:
          mouse(SDL_MOUSEBUTTONUP, 233, 365);
          break;
        case 15:
          check(app.setup_step() == Step::Reset, "reset confirmation");
          capture("setup-reset");
          mouse(SDL_MOUSEBUTTONDOWN, 233, 293);
          break;
        case 17:
          mouse(SDL_MOUSEBUTTONUP, 233, 293);
          break;
        case 19:
          check(app.setup_step() == Step::Reset, "short press cannot erase settings");
          mouse(SDL_MOUSEBUTTONDOWN, 233, 363);
          break;
        case 20:
          mouse(SDL_MOUSEBUTTONUP, 233, 363);
          break;
        case 22:
          check(app.setup_step() == Step::Link, "cancel reset");
          panel->process_key(SDLK_t, true);
          break;
        case 24:
          check(app.setup_step() == Step::Expired, "setup timed out");
          capture("setup-expired");
          mouse(SDL_MOUSEBUTTONDOWN, 233, 363);
          break;
        case 25:
          mouse(SDL_MOUSEBUTTONUP, 233, 363);
          break;
        case 27:
          check(app.setup_step() == Step::Scan, "restart after timeout");
          panel->process_key(SDLK_w, true);
          panel->process_key(SDLK_a, true);
          break;
        case 29:
          check(app.setup_step() == Step::Ready, "voice client connected");
          capture("setup-ready");
          mouse(SDL_MOUSEBUTTONDOWN, 233, 363);
          break;
        case 30:
          mouse(SDL_MOUSEBUTTONUP, 233, 363);
          break;
        case 32:
          check(app.setup_step() == Step::Off && app.state() == State::Idle && !voice.running(),
                "setup complete without opening mic");
          app.tap();
          check(voice.running(), "first conversation");
          app.tap();
          app.navigate(Page::Info);
          break;
        case 37:
          check(app.page() == Page::Info, "info after onboarding");
          capture("setup-info");
          mouse(SDL_MOUSEBUTTONDOWN, 233, 363);
          break;
        case 38:
          mouse(SDL_MOUSEBUTTONUP, 233, 363);
          break;
        case 40:
          check(app.setup_step() == Step::Reset, "reset from device settings");
          mouse(SDL_MOUSEBUTTONDOWN, 233, 293);
          break;
        case 71:
          mouse(SDL_MOUSEBUTTONUP, 233, 293);
          break;
        case 73:
          check(app.setup_step() == Step::Scan && app.page() == Page::Face,
                "a continuous three-second hold restarts setup");
          ESP_LOGI("smoke", "Setup preview passed");
          std::exit(0);
        }
      },
      110, display);
}

inline void run(esphome::sdl::Sdl* display) {
  if (std::getenv("MIMO_SETUP")) {
    run_setup(display);
    return;
  }
  if (std::getenv("MIMO_VOICE_FD")) {
    if (std::getenv("MIMO_TEST_WAKE"))
      run_wake(display);
    else
      run_voice(display);
    return;
  }
  if (std::getenv("MIMO_VERIFY_SETTINGS")) {
    const auto& settings = app.settings();
    check(app.language() == Language::Spanish, "restore display language");
    check(settings.volume > 80 && settings.brightness < 60 && settings.motion < 50 &&
              settings.timeout == 3 && settings.muted && app.state() == State::Muted,
          "restore settings and boot muted");
    check(app.style().theme == Theme::Pixy && app.style().selected == 3 &&
              app.style().hues[3] < 100,
          "restore theme and custom hue");
    check(app.dial() == Dial::Analog, "restore standby clock");
    ESP_LOGI("smoke", "Restart check passed");
    std::exit(0);
  }
  // Space inputs over real ESPHome loop iterations, including LVGL's input and refresh timers.
  lv_timer_create(
      [](lv_timer_t* timer) {
        static int step = 0;
        auto* panel = static_cast<esphome::sdl::Sdl*>(lv_timer_get_user_data(timer));
        auto capture = [panel](const char* name) { check(panel->take_snapshot(name), name); };
        switch (step++) {
        case 0:
          check(app.state() == State::Idle, "boot");
          capture("idle");
          mouse(SDL_MOUSEBUTTONDOWN, 350, 233);
          break;
        case 1:
          mouse(SDL_MOUSEMOTION, 120, 233);
          break;
        case 2:
          mouse(SDL_MOUSEBUTTONUP, 120, 233);
          break;
        case 6:
          check(app.page() == Page::Settings && app.state() == State::Idle, "swipe without start");
          capture("settings");
          mouse(SDL_MOUSEBUTTONDOWN, 233, 137);
          break;
        case 7:
          mouse(SDL_MOUSEMOTION, 335, 137);
          break;
        case 8:
          mouse(SDL_MOUSEBUTTONUP, 335, 137);
          break;
        case 9:
          check(app.settings().volume > 80 && app.page() == Page::Settings, "slider capture");
          mouse(SDL_MOUSEBUTTONDOWN, 233, 400);
          break;
        case 10:
          mouse(SDL_MOUSEBUTTONUP, 233, 400);
          break;
        case 14:
          check(app.page() == Page::Info, "device information");
          capture("info");
          mouse(SDL_MOUSEBUTTONDOWN, 90, 233);
          break;
        case 15:
          mouse(SDL_MOUSEMOTION, 360, 233);
          break;
        case 16:
          mouse(SDL_MOUSEBUTTONUP, 360, 233);
          break;
        case 20:
          check(app.page() == Page::Face, "swipe home");
          mouse(SDL_MOUSEBUTTONDOWN, 233, 233);
          break;
        case 21:
          mouse(SDL_MOUSEBUTTONUP, 233, 233);
          break;
        case 26:
          check(app.state() == State::Listening, "tap to listen");
          capture("listening");
          break;
        case 50:
          check(app.state() == State::Thinking, "thinking");
          capture("thinking");
          break;
        case 66:
          check(app.state() == State::Speaking, "speech");
          capture("speaking");
          mouse(SDL_MOUSEBUTTONDOWN, 233, 233);
          break;
        case 67:
          mouse(SDL_MOUSEBUTTONUP, 233, 233);
          break;
        case 69:
          check(app.state() == State::Idle && !voice.running(), "interruption");
          panel->process_key(SDLK_6, true);
          break;
        case 74:
          check(app.state() == State::Sleeping, "sleep shortcut");
          capture("sleeping");
          mouse(SDL_MOUSEBUTTONDOWN, 233, 233);
          break;
        case 75:
          mouse(SDL_MOUSEBUTTONUP, 233, 233);
          break;
        case 76:
          check(app.state() == State::Idle, "wake without start");
          panel->process_key(SDLK_7, true);
          break;
        case 81:
          capture("muted");
          panel->process_key(SDLK_8, true);
          break;
        case 86:
          capture("disconnected");
          panel->process_key(SDLK_9, true);
          break;
        case 91:
          capture("error");
          panel->process_key(SDLK_1, true);
          break;
        case 98:
          capture("booting");
          panel->process_key(SDLK_TAB, true);
          break;
        case 103:
          mouse(SDL_MOUSEBUTTONDOWN, 250, 209);
          break;
        case 104:
          mouse(SDL_MOUSEBUTTONUP, 250, 209);
          break;
        case 105:
          mouse(SDL_MOUSEBUTTONDOWN, 213, 281);
          break;
        case 106:
          mouse(SDL_MOUSEBUTTONUP, 213, 281);
          break;
        case 111:
          check(app.page() == Page::Style, "open style");
          capture("style");
          mouse(SDL_MOUSEBUTTONDOWN, 233, 126);
          break;
        case 112:
          mouse(SDL_MOUSEBUTTONUP, 233, 126);
          break;
        case 113:
          mouse(SDL_MOUSEBUTTONDOWN, 213, 326);
          break;
        case 114:
          mouse(SDL_MOUSEBUTTONUP, 213, 326);
          break;
        case 115:
          check(app.style().theme == Theme::Kodor && app.settings().motion < 50, "orb and motion");
          app.preview(State::Listening);
          break;
        case 121:
          capture("kodor");
          app.preview(State::Idle);
          app.navigate(Page::Style);
          break;
        case 125:
          mouse(SDL_MOUSEBUTTONDOWN, 341, 126);
          break;
        case 126:
          mouse(SDL_MOUSEBUTTONUP, 341, 126);
          break;
        case 127:
          mouse(SDL_MOUSEBUTTONDOWN, 297, 191);
          break;
        case 128:
          mouse(SDL_MOUSEBUTTONUP, 297, 191);
          break;
        case 129:
          mouse(SDL_MOUSEBUTTONDOWN, 340, 246);
          break;
        case 130:
          mouse(SDL_MOUSEMOTION, 168, 246);
          break;
        case 131:
          mouse(SDL_MOUSEBUTTONUP, 168, 246);
          break;
        case 132:
          check(app.style().theme == Theme::Pixy && app.style().selected == 3 &&
                    app.style().hues[3] < 100 && app.style().hues[0] == 127,
                "independent hue");
          capture("custom");
          app.navigate(Page::Face);
          break;
        case 136:
          capture("pixy");
          app.navigate(Page::Settings);
          break;
        case 141:
          mouse(SDL_MOUSEBUTTONDOWN, 312, 340);
          break;
        case 142:
          mouse(SDL_MOUSEBUTTONUP, 312, 340);
          break;
        case 143:
          mouse(SDL_MOUSEBUTTONDOWN, 154, 340);
          break;
        case 144:
          mouse(SDL_MOUSEBUTTONUP, 154, 340);
          break;
        case 146:
          check(app.state() == State::Muted, "microphone toggle");
          mouse(SDL_MOUSEBUTTONDOWN, 347, 65);
          break;
        case 147:
          mouse(SDL_MOUSEBUTTONUP, 347, 65);
          break;
        case 149:
          check(app.language() == Language::Spanish, "change display language");
          capture("settings-es");
          app.enable_wake_control(false);
          app.provider = "Home Assistant";
          app.set_tailnet_ip("100.100.20.42");
          app.navigate(Page::Info);
          break;
        case 154:
          check(std::string_view(app.device_label()) == "Tailscale 100.100.20.42",
                "show the tailnet address");
          capture("tailscale");
          app.set_tailnet_ip("");
          check(app.device_label() == app.device, "clear stale address on disconnect");
          app.navigate(Page::Settings);
          break;
        case 158:
          app.navigate(Page::Style);
          break;
        case 162:
          mouse(SDL_MOUSEBUTTONDOWN, 233, 387);
          break;
        case 163:
          mouse(SDL_MOUSEBUTTONUP, 233, 387);
          break;
        case 165:
          check(app.dial() == Dial::Analog, "toggle standby");
          app.standby.cards("07:30", "", "", lv_tick_get());
          app.standby.set_timer({81, 125, 1});
          app.preview(State::Sleeping);
          break;
        case 172:
          check(app.standby.mix == 1 && !voice.running(), "sleep to analog clock");
          capture("analog-es");
          app.tap();
          check(app.state() == State::Muted && !voice.running(), "wake respects mute");
          app.navigate(Page::Info);
          break;
        case 177:
          mouse(SDL_MOUSEBUTTONDOWN, 233, 112);
          break;
        case 178:
          mouse(SDL_MOUSEBUTTONUP, 233, 112);
          break;
        case 182:
          check(app.page() == Page::Metrics && app.metrics.cancelled == 1 &&
                    app.metrics.fps.has_value() && app.metrics.memory_kib.has_value(),
                "local diagnostics");
          capture("metrics-es");
          mouse(SDL_MOUSEBUTTONDOWN, 121, 65);
          break;
        case 183:
          mouse(SDL_MOUSEBUTTONUP, 121, 65);
          break;
        case 186:
          check(app.page() == Page::Info, "back from metrics");
          ESP_LOGI("smoke", "Simulator checks passed");
          std::exit(0);
        }
      },
      115, display);
}

} // namespace mimo::smoke
