#pragma once

#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"
#include "face.h"
#include "gesture.h"
#include "settings-view.h"

namespace mimo {

class App {
public:
  void (*on_command)(Command) = nullptr;
  void (*on_settings)(const Settings&, bool) = nullptr;
  const char* device = "Waveshare 1.75C";
  const char* provider = "Home Assistant";

  void begin(lv_obj_t* stage) {
    pref_ = esphome::global_preferences->make_preference<Settings>(0x4D494D01);
    if (!pref_.load(&settings_) || !settings_.valid())
      settings_ = Settings{};
    saved_ = settings_;
    assistant_.begin(lv_tick_get(), settings_.muted);
    animation_.seed(esphome::random_uint32());
    apply();

    surface_ = lv_obj_create(stage);
    lv_obj_remove_style_all(surface_);
    lv_obj_set_size(surface_, 466, 466);
    lv_obj_set_scrollable(surface_, false);
    lv_obj_set_clickable(surface_, true);
    lv_obj_set_press_lock(surface_, true);
    lv_obj_add_event_cb(
        surface_,
        [](lv_event_t* event) { static_cast<App*>(lv_event_get_user_data(event))->handle(event); },
        LV_EVENT_ALL, this);
    lv_timer_create(
        [](lv_timer_t* timer) { static_cast<App*>(lv_timer_get_user_data(timer))->frame(); }, 16,
        this);
    frame();
  }

  void connected(bool online) {
    dispatch(assistant_.connect(online, lv_tick_get()));
    if (surface_)
      lv_obj_invalidate(surface_);
  }
  void listening() { assistant_.progress(State::Listening, lv_tick_get()); }
  void thinking() { assistant_.progress(State::Thinking, lv_tick_get()); }
  void speaking() { assistant_.progress(State::Speaking, lv_tick_get()); }
  void finished() { assistant_.progress(State::Idle, lv_tick_get()); }
  void failed() { assistant_.progress(State::Error, lv_tick_get()); }
  void set_amplitude(float level) { amplitude_ = std::clamp(level, 0.0f, 1.0f); }
  bool is_speaking() const { return assistant_.state() == State::Speaking; }
  State state() const { return assistant_.state(); }
  Page page() const { return page_; }
  const Settings& settings() const { return settings_; }

  void preview(State state) {
    navigate(Page::Face);
    assistant_.preview(state, lv_tick_get());
  }

  void tap() {
    if (surface_)
      dispatch(assistant_.tap(lv_tick_get()));
  }

  void navigate(Page page) {
    assistant_.activity(lv_tick_get());
    if (page == page_)
      return;
    touch_.down = false;
    dragging_ = -1;
    page_ = page;
    slide_start_ = lv_tick_get();
    slide_from_ = offset_;
    save();
  }

private:
  void dispatch(Command command) {
    if (on_command && command != Command::None)
      on_command(command);
  }

  void apply() {
    sleeping_ = state() == State::Sleeping;
    if (on_settings)
      on_settings(settings_, sleeping_);
  }

  void save() {
    if (saved_ == settings_)
      return;
    if (pref_.save(&settings_) && esphome::global_preferences->sync())
      saved_ = settings_;
    else
      ESP_LOGW("mimo", "Could not persist settings");
  }

  int destination() const { return 466 * static_cast<int>(page_); }

  void frame() {
    const auto now = lv_tick_get();
    assistant_.tick(now, touch_.down ? 0 : settings_.sleep_ms());
    if (sleeping_ != (state() == State::Sleeping)) {
      if (state() == State::Sleeping && page_ != Page::Face) {
        page_ = Page::Face;
        slide_start_ = now;
        slide_from_ = offset_;
      }
      apply();
    }
    if (!is_speaking())
      amplitude_ = -1;
    const float level = amplitude_ < 0 ? 0.45f + 0.32f * std::sin(now * 0.012f) : amplitude_;
    const bool changed = animation_.update(state(), now, settings_.motion * 0.01f, level);
    if (offset_ != destination()) {
      const float t = std::min(1.0f, (now - slide_start_) / 265.0f);
      offset_ = slide_from_ + std::lround((destination() - slide_from_) * t * t * (3 - 2 * t));
      lv_obj_invalidate(surface_);
    } else if (page_ == Page::Face && changed) {
      // Keep the QSPI bus free outside the animated region.
      constexpr lv_area_t face_area{60, 80, 405, 345};
      lv_obj_invalidate_area(surface_, &face_area);
    }
  }

  void draw(lv_layer_t* layer) const {
    if (offset_ < 466)
      draw_face(Paint(layer, -offset_), animation_);
    for (Page page : {Page::Settings, Page::Info}) {
      const int dx = static_cast<int>(page) * 466 - offset_;
      if (std::abs(dx) < 466)
        SettingsView::draw(Paint(layer, dx), page, settings_, assistant_.online(), device, provider,
                           dragging_);
    }
  }

  void adjust(int x) {
    SettingsView::adjust(settings_, dragging_, x);
    apply();
    lv_obj_invalidate(surface_);
  }

  void handle(lv_event_t* event) {
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_DRAW_MAIN) {
      draw(lv_event_get_layer(event));
      return;
    }
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING && code != LV_EVENT_RELEASED)
      return;
    lv_point_t point;
    lv_indev_get_point(lv_event_get_indev(event), &point);
    const auto now = lv_tick_get();
    if (code == LV_EVENT_PRESSED) {
      if (offset_ != destination())
        return;
      touch_.press(point.x, point.y, now);
      if (touch_.down && page_ == Page::Settings) {
        dragging_ = SettingsView::slider_at(point.x, point.y);
        if (dragging_ >= 0)
          adjust(point.x);
      }
    } else if (touch_.down && code == LV_EVENT_PRESSING) {
      touch_.move(point.x, point.y);
      if (dragging_ >= 0 && point.x != previous_x_)
        adjust(point.x);
    } else if (touch_.down) {
      const auto gesture = touch_.release(point.x, point.y, now);
      if (dragging_ >= 0) {
        dragging_ = -1;
        lv_obj_invalidate(surface_);
      } else if (gesture == Gesture::Left && page_ == Page::Face) {
        navigate(Page::Settings);
      } else if (gesture == Gesture::Right) {
        navigate(Page::Face);
      } else if (gesture == Gesture::Tap) {
        if (page_ == Page::Face)
          tap();
        else
          settings_tap(point.x, point.y);
      }
      if (state() != State::Sleeping)
        assistant_.activity(now);
      save();
    }
    previous_x_ = point.x;
  }

  void settings_tap(int x, int y) {
    if (page_ == Page::Info) {
      if ((x < 165 && y < 99) || (y >= 330 && y <= 400 && x >= 140 && x <= 326))
        navigate(Page::Settings);
    } else if (x < 165 && y < 96) {
      navigate(Page::Face);
    } else if (y >= 308 && y <= 372 && x >= 80 && x <= 386) {
      if (x < 233) {
        settings_.muted = !settings_.muted;
        dispatch(assistant_.mute(settings_.muted, lv_tick_get()));
      } else {
        settings_.timeout = (settings_.timeout + 1) % Settings::seconds.size();
      }
      apply();
    } else if (y >= 375 && y <= 434) {
      navigate(Page::Info);
    }
    lv_obj_invalidate(surface_);
  }

  Assistant assistant_;
  Animation animation_;
  float amplitude_ = -1;
  Settings settings_, saved_;
  esphome::ESPPreferenceObject pref_;
  Touch touch_;
  int dragging_ = -1, previous_x_ = 0;
  bool sleeping_ = false;
  lv_obj_t* surface_ = nullptr;
  Page page_ = Page::Face;
  int offset_ = 0, slide_from_ = 0;
  uint32_t slide_start_ = 0;
};

inline App app;

} // namespace mimo
