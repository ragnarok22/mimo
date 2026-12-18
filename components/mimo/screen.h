#pragma once

#include "clock-view.h"
#include "esphome/core/helpers.h"
#include "metrics-view.h"
#include "schedule-view.h"
#include "settings-view.h"
#include "setup-view.h"
#include "standby-view.h"
#include "style-view.h"
#include "themes.h"
#include "time-tools.h"
#include "user-preferences.h"
#include <optional>

namespace mimo {

// The only LVGL drawing surface. The models outlive the surface and are never
// copied per frame. Navigation and gestures can be tested without LVGL.
class Screen {
public:
  Screen(const UserPreferences& prefs, const Assistant& assistant, Standby& standby,
         Metrics& metrics, const TimeTools& tools)
      : prefs_(prefs), assistant_(assistant), standby_(standby), metrics_(metrics), tools_(tools) {}

  Navigation navigation;

  lv_obj_t* begin(lv_obj_t* stage) {
    animation_.seed(esphome::random_uint32());
    lv_display_add_event_cb(
        lv_obj_get_display(stage),
        [](lv_event_t* e) { static_cast<Metrics*>(lv_event_get_user_data(e))->rendered(); },
        LV_EVENT_RENDER_READY, &metrics_);
    surface_ = lv_obj_create(stage);
    lv_obj_remove_style_all(surface_);
    lv_obj_set_size(surface_, Navigation::width, Navigation::width);
    lv_obj_set_scrollable(surface_, false);
    lv_obj_set_clickable(surface_, true);
    lv_obj_set_press_lock(surface_, true);
    return surface_;
  }

  bool mounted() const { return surface_ != nullptr; }
  void redraw() const {
    if (surface_)
      lv_obj_invalidate(surface_);
  }

  static std::optional<Pointer> pointer(lv_event_t* event) {
    Phase phase;
    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED:
      phase = Phase::Press;
      break;
    case LV_EVENT_PRESSING:
      phase = Phase::Move;
      break;
    case LV_EVENT_RELEASED:
      phase = Phase::Release;
      break;
    case LV_EVENT_PRESS_LOST:
      return Pointer{Phase::Lost, 0, 0, lv_tick_get()};
    default:
      return {};
    }
    lv_point_t point;
    lv_indev_get_point(lv_event_get_indev(event), &point);
    return Pointer{phase, point.x, point.y, lv_tick_get()};
  }

  void acknowledge() { animation_.acknowledge(); }
  void set_amplitude(float level) { amplitude_ = std::clamp(level, 0.0f, 1.0f); }

  void refresh_setup(uint32_t now, Step step, bool holding) {
    if (now / 100 == setup_frame_)
      return;
    setup_frame_ = now / 100;
    if (step == Step::Waiting || step == Step::Joining || holding)
      redraw();
    else {
      constexpr lv_area_t eyes{172, 20, 294, 110};
      lv_obj_invalidate_area(surface_, &eyes);
    }
  }

  void refresh(uint32_t now, bool chat) {
    if (navigation.page() == Page::Metrics && now - metrics_refresh_ >= 1000) {
      metrics_refresh_ = now;
      redraw();
    }
    const auto state = assistant_.state();
    if (state != State::Speaking)
      amplitude_ = -1;
    const float level = amplitude_ < 0 ? 0.45f + 0.32f * std::sin(now * 0.012f) : amplitude_;
    const auto motion = prefs_.settings.motion;
    const bool changed = animation_.update(state, now, motion * 0.01f, level);
    const bool clock = state == State::Sleeping && prefs_.dial != Dial::Face;
    const bool fade = standby_.update(now, clock);
    const bool show_end = chat && state == State::Idle && standby_.mix == 0;
    if (show_end != show_end_) {
      show_end_ = show_end;
      redraw();
    }
    if (fade || standby_.ringing != ringing_ || assistant_.watching() != indicator_) {
      ringing_ = standby_.ringing;
      indicator_ = assistant_.watching();
      redraw();
    }
    if (navigation.advance(now)) {
      redraw();
    } else if (navigation.page() == Page::Face && standby_.mix < 1 &&
               (changed || (prefs_.style.theme == Theme::Kodor && motion &&
                            orb_drift_ != animation_.drift()))) {
      orb_drift_ = animation_.drift();
      // Keep the QSPI bus free outside the animated region.
      constexpr lv_area_t face_area{56, 60, 409, 378};
      lv_obj_invalidate_area(surface_, &face_area);
    }
  }

  void draw(lv_layer_t* layer, Slider dragging, const DeviceInfo& info) const {
    const auto accent = lv_color_hsv_to_rgb(prefs_.style.hue(), 55, 100);
    if (tools_.plan.ringing()) {
      const Paint p(layer, 0);
      ScheduleView{p, prefs_.locale, accent}.alert(tools_.plan.current());
      return;
    }
    const int offset = navigation.offset();
    if (offset < Navigation::width)
      draw_home(Paint(layer, -offset));
    for (Page page : {Page::Settings, navigation.detail()}) {
      const int dx = Navigation::position(page) - offset;
      if (std::abs(dx) >= Navigation::width)
        continue;
      const Paint p(layer, dx);
      if (page == Page::Clock && tools_.editing_zone)
        ClockView::draw(p, tools_.zone.draft, tools_.sample.at(tools_.zone.draft), prefs_.locale,
                        accent);
      else if (page == Page::Clock)
        ScheduleView{p, prefs_.locale, accent}.draw(tools_.plan, tools_.editor,
                                                    standby_.clock.valid());
      else if (page == Page::Metrics)
        MetricsView::draw(p, metrics_, prefs_.locale);
      else if (page == Page::Style)
        StyleView::draw(p, prefs_.style, prefs_.settings, prefs_.dial, prefs_.locale);
      else
        SettingsView::draw(p, page, prefs_.settings, assistant_.online(), info, dragging,
                           prefs_.locale);
    }
  }

private:
  void draw_home(const Paint& face) const {
    const auto mix = standby_.mix;
    if (mix < 0.5f) {
      draw_theme(face, animation_, prefs_.style);
      if (standby_.ringing)
        face.text(103, 350, 260, prefs_.locale("Time's up", "Fin del temporizador"),
                  lv_color_hex(0xffbf76), &lv_font_montserrat_16);
    } else
      StandbyView::draw(face, standby_, prefs_.dial,
                        lv_color_hsv_to_rgb(prefs_.style.hue(), 65, 100), prefs_.locale,
                        assistant_.online(), prefs_.settings.muted);
    if (mix > 0 && mix < 1)
      face.pill(233, 233, 466, 466, lv_color_black(),
                std::lround(255 * (1 - std::abs(2 * mix - 1))), 0, nullptr, 0);
    if (show_end_) {
      face.pill(233, 410, 182, 46, lv_color_hex(0x132831));
      face.text(142, 410, 182, prefs_.locale("End chat", "Finalizar chat"), lv_color_hex(0x63f1eb),
                &lv_font_montserrat_16);
    }
    if (assistant_.watching())
      face.pill(233 + standby_.dx(), (show_end_ ? 374 : 387) + standby_.dy(), 10, 10,
                lv_color_hex(0xffac70));
  }

  const UserPreferences& prefs_;
  const Assistant& assistant_;
  Standby& standby_;
  Metrics& metrics_;
  const TimeTools& tools_;
  lv_obj_t* surface_ = nullptr;
  Animation animation_;
  float amplitude_ = -1;
  bool show_end_ = false;
  bool indicator_ = false, ringing_ = false;
  int orb_drift_ = 0;
  uint32_t setup_frame_ = 0, metrics_refresh_ = 0;
};

} // namespace mimo
