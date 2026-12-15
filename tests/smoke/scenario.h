#pragma once

#include "simulator/desktop.h"
#include <cstdlib>
#include <deque>
#include <functional>
#include <string>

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

// Test-only actions run on the LVGL thread. Pump the real event loop between
// mouse events and wait for observable states instead of counting timer ticks.
class Scenario {
public:
  explicit Scenario(esphome::sdl::Sdl* panel) : panel_(panel) {}

  void then(std::function<void()> action) {
    steps_.push_back({[action] {
                        action();
                        return true;
                      },
                      nullptr});
  }

  void until(std::function<bool()> ready, const char* description) {
    steps_.push_back({ready, description});
  }

  void wait(uint32_t ms) {
    steps_.push_back({[this, ms] { return lv_tick_get() - since_ >= ms; }, "wait"});
  }

  void tap(int x, int y, uint32_t hold = 90) {
    then([=] { mouse(SDL_MOUSEBUTTONDOWN, x, y); });
    wait(hold);
    then([=] { mouse(SDL_MOUSEBUTTONUP, x, y); });
    wait(80);
  }

  void drag(int from, int to, int y) {
    then([=] { mouse(SDL_MOUSEBUTTONDOWN, from, y); });
    wait(90);
    then([=] { mouse(SDL_MOUSEMOTION, to, y); });
    wait(90);
    then([=] { mouse(SDL_MOUSEBUTTONUP, to, y); });
    wait(80);
  }

  void key(int code) {
    then([this, code] { panel_->process_key(code, true); });
  }

  void capture(std::string name) {
    then([this, name] { check(panel_->take_snapshot(name.c_str()), name.c_str()); });
  }

  void page(Page page) {
    until([page] { return app.page() == page; }, "expected page");
    wait(310); // Allow the 265 ms slide to settle before touching a control.
  }

  void state(State state, const char* description) {
    until([state] { return app.state() == state; }, description);
  }

  void run() {
    since_ = lv_tick_get();
    lv_timer_create(
        [](lv_timer_t* timer) { static_cast<Scenario*>(lv_timer_get_user_data(timer))->tick(); },
        10, this);
  }

private:
  void tick() {
    if (steps_.empty()) {
      ESP_LOGI("smoke", "Simulator checks passed");
      std::exit(0);
    }
    auto& step = steps_.front();
    if (!step.ready()) {
      check(lv_tick_get() - since_ < 7000, step.description);
      return;
    }
    steps_.pop_front();
    since_ = lv_tick_get();
  }

  struct Task {
    std::function<bool()> ready;
    const char* description;
  };
  std::deque<Task> steps_;
  esphome::sdl::Sdl* panel_;
  uint32_t since_ = 0;
};

} // namespace mimo::smoke
