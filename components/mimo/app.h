#pragma once

#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"
#include "gesture.h"
#include "metrics-view.h"
#include "settings-view.h"
#include "setup-view.h"
#include "standby-view.h"
#include "themes.h"
#include "voice-driver.h"
#include <string>
#include <string_view>

namespace mimo {

class App {
public:
  void (*on_reset)() = nullptr;
  void (*on_restart)() = nullptr;
  void (*on_command)(Command) = nullptr;
  void (*on_settings)(const Settings&, bool) = nullptr;
  const char* device = "Waveshare 1.75C";
  const char* provider = "Home Assistant";

  Standby standby;
  Metrics metrics;
  void mark(Mark stage) { metrics.mark(stage, lv_tick_get()); }
  Dial dial() const { return dial_; }
  void begin(lv_obj_t* stage) {
    dial_pref_ = esphome::global_preferences->make_preference<Dial>(0x4D494D05);
    if (!dial_pref_.load(&dial_) || dial_ > Dial::Face)
      dial_ = Dial::Digital;
    pref_ = esphome::global_preferences->make_preference<Settings>(0x4D494D01);
    if (!pref_.load(&settings_) || !settings_.valid())
      settings_ = Settings{};
    saved_ = settings_;
    style_pref_ = esphome::global_preferences->make_preference<Appearance>(0x4D494D04);
    if (!style_pref_.load(&style_) || !style_.valid())
      style_ = {};
    saved_style_ = style_;
    // Keep the original five-byte settings record valid across upgrades.
    language_pref_ = esphome::global_preferences->make_preference<uint8_t>(0x4D494D03);
    uint8_t language = 0;
    if (language_pref_.load(&language) && language == static_cast<uint8_t>(Language::Spanish))
      locale_.language = Language::Spanish;
    assistant_.begin(lv_tick_get(), settings_.muted);
    animation_.seed(esphome::random_uint32());
    apply();

    lv_display_add_event_cb(
        lv_obj_get_display(stage),
        [](lv_event_t* e) { static_cast<App*>(lv_event_get_user_data(e))->metrics.rendered(); },
        LV_EVENT_RENDER_READY, this);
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

  SetupWifi& setup_wifi() { return setup_.wifi; }
  Step setup_step() const { return setup_.step; }

  void setup_start(lv_obj_t* qr) {
    page_ = Page::Face;
    offset_ = slide_from_ = 0;
    dragging_ = -1;
    setup_qr_ = qr;
    setup_.step = Step::Waiting;
    setup_changed();
  }

  void setup_status(bool portal, bool joining, bool retry) {
    const auto before = setup_.step;
    setup_.status(portal, joining, retry);
    if (before != setup_.step)
      setup_changed();
  }

  void setup_link(const char* address) {
    if (!setup_.active())
      return;
    setup_.link(address);
    setup_.assist(assistant_.online());
    setup_changed();
  }

  void setup_expired() {
    if (setup_.active() && setup_.step != Step::Ready) {
      setup_.step = Step::Expired;
      setup_changed();
    }
  }

  // The tunnel can be ready before Assist pairs. Never infer one from the other.
  void set_tailnet_ip(std::string_view ip) {
    network_detail_.clear();
    if (!ip.empty() && ip != "0.0.0.0")
      network_detail_.assign("Tailscale ").append(ip);
    if (surface_ && page_ == Page::Info)
      lv_obj_invalidate(surface_);
  }

  const char* device_label() const {
    return network_detail_.empty() ? device : network_detail_.c_str();
  }

  void connected(bool online) {
    metrics.connection(online);
    const auto before = setup_.step;
    setup_.assist(online);
    if (before != setup_.step)
      setup_changed();
    dispatch(assistant_.connect(online, lv_tick_get()));
    if (surface_)
      lv_obj_invalidate(surface_);
  }
  void enable_wake_control(bool persist) {
    wake_available_ = true;
    persist_wake_ = persist;
    if (persist) {
      wake_pref_ = esphome::global_preferences->make_preference<uint8_t>(0x4D494D02);
      uint8_t stored = 0;
      wake_enabled_ = wake_pref_.load(&stored) && stored == 1;
    }
  }
  bool watching() const { return assistant_.watching(); }
  bool wake_enabled() const { return wake_enabled_; }
  void toggle_wake() {
    if (wake_available_ && !setup_.active())
      set_wake(!wake_enabled_);
  }
  void listening() {
    if (watching()) {
      metrics.start(lv_tick_get());
      assistant_.detected(lv_tick_get());
      navigate(Page::Face);
    } else {
      assistant_.progress(State::Listening, lv_tick_get());
    }
  }
  void thinking() { assistant_.progress(State::Thinking, lv_tick_get()); }
  void speaking() { assistant_.progress(State::Speaking, lv_tick_get()); }
  void finished() {
    metrics.finish(lv_tick_get());
    if (assistant_.active())
      animation_.acknowledge();
    assistant_.stop_watch(lv_tick_get());
    assistant_.progress(State::Idle, lv_tick_get());
  }
  void failed() {
    if (watching() || assistant_.active())
      metrics.fail();
    if (watching()) {
      set_wake(false);
      ESP_LOGW("mimo", "Wake word disabled. Check the Assist pipeline.");
      return;
    }
    assistant_.progress(State::Error, lv_tick_get());
  }
  void set_amplitude(float level) { amplitude_ = std::clamp(level, 0.0f, 1.0f); }
  bool is_speaking() const { return assistant_.state() == State::Speaking; }
  State state() const { return assistant_.state(); }
  Page page() const { return page_; }
  Language language() const { return locale_.language; }
  const Appearance& style() const { return style_; }
  const Settings& settings() const { return settings_; }

  void preview(State state) {
    if (setup_.active())
      return;
    navigate(Page::Face);
    assistant_.preview(state, lv_tick_get());
  }

  void tap() {
    if (surface_ && !setup_.active())
      dispatch(assistant_.tap(lv_tick_get()));
  }

  void navigate(Page page) {
    if (setup_.active())
      return;
    assistant_.activity(lv_tick_get());
    if (page == page_)
      return;
    touch_.down = false;
    dragging_ = -1;
    page_ = page;
    lv_obj_invalidate(surface_);
    if (page == Page::Style || page == Page::Info || page == Page::Metrics)
      detail_ = page;
    slide_start_ = lv_tick_get();
    slide_from_ = offset_;
    save();
  }

private:
  void toggle_language() {
    locale_.toggle();
    const auto value = static_cast<uint8_t>(locale_.language);
    if (!language_pref_.save(&value) || !esphome::global_preferences->sync())
      ESP_LOGW("mimo", "Could not save display language");
    lv_obj_invalidate(surface_);
  }

  void set_wake(bool enabled) {
    wake_enabled_ = enabled;
    if (!enabled)
      dispatch(assistant_.stop_watch(lv_tick_get()));
    if (persist_wake_) {
      const uint8_t value = enabled;
      if (!wake_pref_.save(&value) || !esphome::global_preferences->sync())
        ESP_LOGW("mimo", "Could not save wake preference");
    }
    lv_obj_invalidate(surface_);
  }

  void setup_changed() {
    if (setup_.active())
      dispatch(assistant_.stop_watch(lv_tick_get()));
    touch_.down = false;
    reset_hold_ = false;
    assistant_.activity(lv_tick_get());
#if LV_USE_QRCODE
    if (setup_qr_) {
      const bool scan = setup_.step == Step::Scan || setup_.step == Step::Retry;
      if (scan) {
        // Both fields are restricted to ASCII letters, digits and hyphens.
        char payload[96];
        std::snprintf(payload, sizeof(payload), "WIFI:T:WPA;S:%s;P:%s;;", setup_.wifi.network,
                      setup_.wifi.passphrase.c_str());
        lv_qrcode_set_quiet_zone(setup_qr_, true);
        if (lv_qrcode_update(setup_qr_, payload, std::strlen(payload)) != LV_RESULT_OK)
          setup_.step = Step::Help;
      }
      lv_obj_set_hidden(setup_qr_, !scan || setup_.step == Step::Help);
    }
#endif
    if (surface_)
      lv_obj_invalidate(surface_);
  }

  void setup_tap(int x, int y) {
    const bool button = x >= 110 && x <= 356 && y >= 328 && y <= 401;
    switch (setup_.step) {
    case Step::Scan:
    case Step::Retry:
      if (y >= 385 && x >= 264 && x <= 340)
        toggle_language();
      else if (y >= 385 && x < 264)
        setup_.step = Step::Help;
      break;
    case Step::Help:
      if (button)
        setup_.step = Step::Scan;
      break;
    case Step::Ready:
      if (button)
        setup_.step = Step::Off;
      break;
    case Step::Expired:
      if (button && on_restart)
        on_restart();
      break;
    case Step::Link:
      if (button && on_reset)
        confirm_reset();
      break;
    case Step::Reset:
      if (button) {
        setup_.step = reset_from_;
        setup_.assist(assistant_.online());
      }
      break;
    default:
      return;
    }
    setup_changed();
  }

  void confirm_reset() {
    reset_from_ = setup_.step;
    setup_.step = Step::Reset;
    setup_changed();
  }

  void dispatch(Command command) {
    if (command == Command::Start)
      metrics.start(lv_tick_get());
    if (command == Command::Stop)
      metrics.cancel();
    if (on_command && command != Command::None)
      on_command(command);
  }

  void apply() {
    sleeping_ = state() == State::Sleeping;
    if (on_settings)
      on_settings(settings_, sleeping_);
  }

  void save() {
    if (saved_style_ != style_) {
      if (style_pref_.save(&style_) && esphome::global_preferences->sync())
        saved_style_ = style_;
      else
        ESP_LOGW("mimo", "Could not save appearance");
    }
    if (saved_ == settings_)
      return;
    if (pref_.save(&settings_) && esphome::global_preferences->sync())
      saved_ = settings_;
    else
      ESP_LOGW("mimo", "Could not persist settings");
  }

  static int position(Page page) {
    return page == Page::Face ? 0 : page == Page::Settings ? 466 : 932;
  }
  int destination() const { return position(page_); }

  void frame() {
    const auto now = lv_tick_get();
    metrics.sample(now, page_ == Page::Face && !sleeping_ && !setup_.active() && offset_ == 0);
    if (page_ == Page::Metrics && now - metrics_refresh_ >= 1000) {
      metrics_refresh_ = now;
      lv_obj_invalidate(surface_);
    }
    assistant_.tick(now, touch_.down || setup_.active() ? 0 : settings_.sleep_ms());
    if (setup_.active()) {
      if (now / 100 != setup_frame_) {
        setup_frame_ = now / 100;
        constexpr lv_area_t eyes{172, 20, 294, 110};
        lv_obj_invalidate_area(surface_, &eyes);
        if (setup_.step == Step::Waiting || setup_.step == Step::Joining || reset_hold_)
          lv_obj_invalidate(surface_);
      }
      return;
    }
    dispatch(assistant_.watch(wake_enabled_, now));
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
    const bool fade = standby.update(now, sleeping_ && dial_ != Dial::Face);
    if (fade || (standby.ringing != ringing_)) {
      ringing_ = standby.ringing;
      lv_obj_invalidate(surface_);
    }
    if (watching() != indicator_) {
      indicator_ = watching();
      lv_obj_invalidate(surface_);
    }
    if (offset_ != destination()) {
      const float t = std::min(1.0f, (now - slide_start_) / 265.0f);
      offset_ = slide_from_ + std::lround((destination() - slide_from_) * t * t * (3 - 2 * t));
      lv_obj_invalidate(surface_);
    } else if (page_ == Page::Face && standby.mix < 1 &&
               (changed || (style_.theme == Theme::Kodor && settings_.motion &&
                            orb_drift_ != animation_.drift()))) {
      orb_drift_ = animation_.drift();
      // Keep the QSPI bus free outside the animated region.
      constexpr lv_area_t face_area{56, 60, 409, 378};
      lv_obj_invalidate_area(surface_, &face_area);
    }
  }

  void draw(lv_layer_t* layer) const {
    if (setup_.active()) {
      SetupView::draw(Paint(layer, 0), setup_, lv_tick_get(), locale_);
      if (reset_hold_)
        Paint(layer, 0).pill(233, 318,
                             std::min<uint32_t>(210u, (lv_tick_get() - reset_since_) * 210 / 3000),
                             4, lv_color_hex(0xff9980));
      return;
    }
    if (offset_ < 466) {
      const Paint face(layer, -offset_);
      if (standby.mix < 0.5f) {
        draw_theme(face, animation_, style_);
        if (standby.ringing)
          face.text(103, 350, 260, locale_("Time's up", "Fin del temporizador"),
                    lv_color_hex(0xffbf76), &lv_font_montserrat_16);
      } else
        StandbyView::draw(face, standby, dial_, lv_color_hsv_to_rgb(style_.hue(), 65, 100), locale_,
                          assistant_.online(), settings_.muted);
      if (standby.mix > 0 && standby.mix < 1)
        face.pill(233, 233, 466, 466, lv_color_black(),
                  std::lround(255 * (1 - std::abs(2 * standby.mix - 1))), 0, nullptr, 0);
      if (watching())
        face.pill(233 + standby.dx(), 387 + standby.dy(), 10, 10, lv_color_hex(0xffac70));
    }
    for (Page page : {Page::Settings, detail_}) {
      const int dx = position(page) - offset_;
      if (std::abs(dx) >= 466)
        continue;
      if (page == Page::Metrics)
        MetricsView::draw(Paint(layer, dx), metrics, locale_);
      else if (page == Page::Style)
        StyleView::draw(Paint(layer, dx), style_, settings_, dial_, locale_);
      else
        SettingsView::draw(Paint(layer, dx), page, settings_, assistant_.online(), device_label(),
                           provider, dragging_, on_reset != nullptr, wake_available_, wake_enabled_,
                           locale_);
    }
  }

  void adjust(int x) {
    if (dragging_ == 3) {
      style_.hues[style_.selected] =
          std::clamp((x - StyleView::left) * 255 / (StyleView::right - StyleView::left), 0, 255);
    } else {
      SettingsView::adjust(settings_, dragging_, x);
      if (dragging_ != 2)
        apply();
    }
    lv_obj_invalidate(surface_);
  }

  void handle(lv_event_t* event) {
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_DRAW_MAIN) {
      draw(lv_event_get_layer(event));
      return;
    }
    if (code == LV_EVENT_PRESS_LOST && setup_.active()) {
      reset_hold_ = false;
      touch_.down = false;
      lv_obj_invalidate(surface_);
      return;
    }
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING && code != LV_EVENT_RELEASED)
      return;
    lv_point_t point;
    lv_indev_get_point(lv_event_get_indev(event), &point);
    const auto now = lv_tick_get();
    if (setup_.active()) {
      if (code == LV_EVENT_PRESSED) {
        touch_.press(point.x, point.y, now);
        reset_hold_ = setup_.step == Step::Reset && point.x >= 105 && point.x <= 361 &&
                      point.y >= 264 && point.y <= 322;
        reset_since_ = now;
      } else if (code == LV_EVENT_PRESSING) {
        touch_.move(point.x, point.y);
        if (reset_hold_ &&
            (std::abs(point.x - touch_.start_x) > 14 || std::abs(point.y - touch_.start_y) > 14)) {
          reset_hold_ = false;
          lv_obj_invalidate(surface_);
        } else if (reset_hold_ && now - reset_since_ >= 3000) {
          reset_hold_ = false;
          touch_.down = false;
          if (on_reset)
            on_reset();
        }
      } else {
        if (reset_hold_)
          lv_obj_invalidate(surface_);
        reset_hold_ = false;
        if (touch_.release(point.x, point.y, now) == Gesture::Tap)
          setup_tap(point.x, point.y);
      }
      return;
    }
    if (code == LV_EVENT_PRESSED) {
      if (offset_ != destination())
        return;
      touch_.press(point.x, point.y, now);
      if (touch_.down && (page_ == Page::Settings || page_ == Page::Style)) {
        dragging_ = page_ == Page::Style ? StyleView::slider_at(point.x, point.y)
                                         : SettingsView::slider_at(point.x, point.y);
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
    if (page_ == Page::Metrics) {
      if (x < 165 && y < 99)
        navigate(Page::Info);
    } else if (page_ == Page::Style) {
      if (x < 165 && y < 99)
        navigate(Page::Settings);
      else if (std::abs(x - 233) <= 122 && std::abs(y - 387) <= 24) {
        dial_ = static_cast<Dial>((static_cast<int>(dial_) + 1) % 3);
        if (!dial_pref_.save(&dial_) || !esphome::global_preferences->sync())
          ESP_LOGW("mimo", "Could not save standby clock");
      } else
        StyleView::select(style_, x, y);
    } else if (page_ == Page::Info) {
      if (std::abs(x - 233) <= 98 && std::abs(y - 112) <= 22)
        navigate(Page::Metrics);
      else if (wake_available_ && y >= 226 && y <= 280 && x >= 82 && x <= 384)
        toggle_wake();
      else if (on_reset && y >= 330 && y <= 400 && x >= 140 && x <= 326 && !assistant_.active())
        confirm_reset();
      else if ((x < 165 && y < 99) || (y >= 330 && y <= 400 && x >= 140 && x <= 326))
        navigate(Page::Settings);
    } else if (x >= 310 && x <= 384 && y >= 40 && y <= 90) {
      toggle_language();
    } else if (x < 165 && y < 96) {
      navigate(Page::Face);
    } else if (y >= 238 && y <= 298 && x >= 76 && x <= 390) {
      navigate(Page::Style);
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

  std::string network_detail_;
  Locale locale_;
  esphome::ESPPreferenceObject language_pref_;
  Onboarding setup_;
  Step reset_from_ = Step::Off;
  lv_obj_t* setup_qr_ = nullptr;
  bool reset_hold_ = false;
  uint32_t reset_since_ = 0, setup_frame_ = 0;
  Assistant assistant_;
  esphome::ESPPreferenceObject wake_pref_;
  bool wake_available_ = false, wake_enabled_ = false, persist_wake_ = false;
  Animation animation_;
  float amplitude_ = -1;
  esphome::ESPPreferenceObject dial_pref_;
  Dial dial_ = Dial::Digital;
  bool ringing_ = false;
  Appearance style_, saved_style_;
  int orb_drift_ = 0;
  esphome::ESPPreferenceObject style_pref_;
  Settings settings_, saved_;
  esphome::ESPPreferenceObject pref_;
  Touch touch_;
  int dragging_ = -1, previous_x_ = 0;
  bool indicator_ = false, sleeping_ = false;
  lv_obj_t* surface_ = nullptr;
  Page page_ = Page::Face, detail_ = Page::Info;
  int offset_ = 0, slide_from_ = 0;
  uint32_t slide_start_ = 0, metrics_refresh_ = 0;
};

inline App app;

} // namespace mimo
