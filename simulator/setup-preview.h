#pragma once

#include "mimo/app.h"
#include <cstdlib>
#include <sys/socket.h>

namespace mimo::preview {

inline lv_obj_t* qr_code = nullptr;
inline int input = -1;

inline void start() {
  app.connected(false);
  app.navigate(Page::Face);
  // Fixed sample bytes keep screenshots reproducible without using a real network.
  app.setup_wifi().assign("Mimo ab1234",
                          {3, 0, 42, 1, 7, 24, 14, 29, 5, 18, 30, 4, 26, 8, 10, 23, 20, 31, 9, 3});
  app.use_provider({});
  app.setup_start(
      qr_code,
      {ProviderOptions::bit(ProviderId::Assist) | ProviderOptions::bit(ProviderId::Hermes), 0},
      true);
  app.setup_status(true, false, false);
}

inline void advance(char key) {
  if (key == 'r') {
    start();
  } else if (app.setup_step() != Step::Off && app.setup_step() != Step::Reset) {
    switch (key) {
    case 'j':
      app.setup_status(true, true, false);
      break;
    case 'e':
      app.setup_status(true, false, true);
      break;
    case 'w':
      app.setup_link("192.168.1.42");
      break;
    case 'a':
      app.preview_pair(ProviderId::Assist);
      break;
    case 'h':
      app.preview_pair(ProviderId::Hermes);
      break;
    case 't':
      app.setup_expired();
      break;
    }
  }
}

inline void attach(esphome::sdl::Sdl* panel, lv_obj_t* qr) {
  qr_code = qr;
  start();
  app.on_reset = start;
  app.on_restart = start;
  for (char key : {'j', 'e', 'w', 'a', 'h', 't', 'r'})
    panel->add_key_listener(key, [key](bool down) {
      if (down)
        advance(key);
    });
  if (const char* value = std::getenv("MIMO_SETUP_FD")) {
    input = std::atoi(value);
    lv_timer_create(
        [](lv_timer_t*) {
          char keys[16];
          const auto n = ::recv(input, keys, sizeof(keys), MSG_DONTWAIT);
          for (int i = 0; i < n; ++i)
            advance(keys[i]);
        },
        50, nullptr);
  }
  ESP_LOGI("mimo",
           "Setup preview | J joining, E retry, W Wi-Fi, A Assist, H Hermes, T timeout, R restart");
}

} // namespace mimo::preview
