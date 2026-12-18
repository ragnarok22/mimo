#pragma once

#include "desktop-chime.h"
#include "esphome/components/sdl/sdl_esphome.h"
#include "mimo/app.h"
#include "setup-preview.h"
#include "simulated-voice.h"
#include "voice-bridge.h"
#include <ctime>
#include <sys/resource.h>

namespace mimo {

inline SimulatedVoice voice;

inline void prepare_window() {
  // We only use key events. Avoid starting Cocoa's text input service on the first shortcut.
  SDL_StopTextInput();

  // Request focus before the animation and voice timers start.
  const char* driver = SDL_GetCurrentVideoDriver();
  if (!driver || SDL_strcmp(driver, "cocoa") != 0 ||
      SDL_GetHintBoolean(SDL_HINT_MAC_BACKGROUND_APP, SDL_FALSE))
    return;

  // Peek at the window ID without consuming any events meant for ESPHome.
  SDL_PumpEvents();
  SDL_Event event;
  if (SDL_GetKeyboardFocus() ||
      SDL_PeepEvents(&event, 1, SDL_PEEKEVENT, SDL_WINDOWEVENT, SDL_WINDOWEVENT) != 1)
    return;
  auto* window = SDL_GetWindowFromID(event.window.windowID);
  if (!window)
    return;

  SDL_RaiseWindow(window);
  const auto start = SDL_GetTicks();
  while (SDL_GetTicks() - start < 100) {
    SDL_PumpEvents();
    if (SDL_GetKeyboardFocus() == window)
      break;
    SDL_Delay(1);
  }
}

inline void simulate(lv_timer_t*) {
  const auto now = lv_tick_get();
  if (voice.running()) {
    const State phase = voice.phase(now);
    if (phase != app.state()) {
      if (phase == State::Thinking)
        app.thinking();
      else if (phase == State::Speaking)
        app.speaking();
      else if (phase == State::Idle) {
        voice.stop();
        app.finished();
      }
    }
  }
  if (app.is_speaking())
    app.set_amplitude(SimulatedVoice::amplitude(now));
}

inline void start_simulator(esphome::sdl::Sdl* panel, lv_obj_t* stage, lv_obj_t* qr) {
  app.device = nullptr;
  lv_timer_create(
      [](lv_timer_t*) {
        static DesktopChime chime;
        chime.tick(app.alert_sound(), app.settings().volume, lv_tick_get());
      },
      80, nullptr);
  lv_timer_create(
      [](lv_timer_t*) {
        struct rusage usage{};
        if (getrusage(RUSAGE_SELF, &usage) == 0) {
#ifdef __APPLE__
          app.metrics.memory_kib = usage.ru_maxrss / 1024;
#else
          app.metrics.memory_kib = usage.ru_maxrss;
#endif
        }
        auto now = std::time(nullptr);
        std::tm local{};
        if (localtime_r(&now, &local))
          app.sync_clock(now, {local.tm_hour, local.tm_min, local.tm_mday, local.tm_mon + 1,
                               local.tm_year + 1900});
      },
      1000, nullptr);
  lv_obj_set_style_bg_color(lv_screen_active(), lv_color_hex(0x202c36), 0);
  lv_obj_set_style_radius(stage, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_clip_corner(stage, true, 0);
  lv_obj_add_event_cb(
      stage,
      [](lv_event_t* e) {
        const int dim = (100 - app.settings().brightness) * 2;
        Paint(lv_event_get_layer(e), 0).pill(233, 233, 466, 466, lv_color_black(), dim);
      },
      LV_EVENT_DRAW_POST, nullptr);

  if (voice_bridge.attach([](ProviderId id) { voice_bridge.select(id); })) {
    app.on_command = [](Command command) { voice_bridge.command(command); };
    app.on_forget = [] { voice_bridge.forget(); };
    app.on_settings = [](const Settings& settings, bool) { voice_bridge.volume(settings.volume); };
    lv_timer_create([](lv_timer_t*) { voice_bridge.poll(); }, 10, nullptr);
    panel->add_key_listener(SDLK_w, [](bool down) {
      if (down)
        app.toggle_wake();
    });
    ESP_LOGI("mimo", "Live voice | Space talk/stop | Tab settings | Esc face | F12 snapshot");
  } else {
    ESP_LOGI("mimo", "1-9 expressions | Space talk/stop | Tab settings | Esc face | F12 snapshot");
    app.use_provider({});
    if (std::getenv("MIMO_SETUP"))
      preview::attach(panel, qr);
    else
      app.connected(true);
    app.on_command = [](Command command) {
      if (command == Command::Start)
        voice.start(lv_tick_get());
      else
        voice.stop();
    };
    lv_timer_create(simulate, 20, nullptr);

    constexpr State states[]{State::Booting,  State::Idle,         State::Listening,
                             State::Thinking, State::Speaking,     State::Sleeping,
                             State::Muted,    State::Disconnected, State::Error};
    int key = SDLK_1;
    for (State state : states) {
      panel->add_key_listener(key++, [state](bool down) {
        if (down) {
          voice.stop();
          app.preview(state);
        }
      });
    }
  }
  panel->add_key_listener(SDLK_SPACE, [](bool down) {
    if (down && app.page() == Page::Face)
      app.tap();
  });
  panel->add_key_listener(SDLK_TAB, [](bool down) {
    if (down)
      app.navigate(app.page() == Page::Face ? Page::Settings : Page::Face);
  });
  panel->add_key_listener(SDLK_ESCAPE, [](bool down) {
    if (down)
      app.navigate(Page::Face);
  });
}

} // namespace mimo
