#pragma once

#include "chime.h"
#include "conversation.h"
#include "provider-options.h"
#include "screen.h"
#include "voice-driver.h"
#include <string>
#include <string_view>

namespace mimo {

// Provider callbacks and device side effects meet here. Views and gesture
// handlers do not start voice sessions or write to flash.
class App {
public:
  Conversation conversation;
  void (*on_forget)() = nullptr;
  void (*on_reset)() = nullptr;
  void (*on_restart)() = nullptr;
  void (*on_command)(Command) = nullptr;
  void (*on_settings)(const Settings&, bool) = nullptr;
  const char* device = "Waveshare 1.75C";
  void (*on_select)(ProviderId) = nullptr;
  void offer_providers(ProviderOptions options) {
    options_ = options;
    select_provider(options.resolve(prefs_.preferred).id, false);
  }
  bool can_switch() const { return on_select && options_.next(provider_.id) != provider_.id; }
  VoiceProfile provider() const { return provider_; }
  void use_provider(VoiceProfile profile, bool persist_wake = false) {
    provider_ = profile;
    prefs_.configure_wake(profile.wake, persist_wake);
    screen_.redraw();
  }

  TimeTools tools;
  bool alert_sound() const { return tools.audible(lv_tick_get()) && settings().volume > 0; }
  Zone zone() const { return prefs_.zone; }
  void sync_clock(std::time_t epoch, Clock local) {
    tools.sample = {epoch, local};
    standby.set_time(tools.sample.at(prefs_.zone));
    if (page() == Page::Clock)
      screen_.redraw();
  }

  Standby standby;
  Metrics metrics;
  void mark(Mark stage) { metrics.mark(stage, lv_tick_get()); }
  Dial dial() const { return prefs_.dial; }
  void begin(lv_obj_t* stage) {
    prefs_.load();
    prefs_.load_alarms(tools.plan.alarms);
    assistant_.begin(lv_tick_get(), settings().muted);
    apply();
    auto* surface = screen_.begin(stage);
    lv_obj_add_event_cb(
        surface,
        [](lv_event_t* event) { static_cast<App*>(lv_event_get_user_data(event))->handle(event); },
        LV_EVENT_ALL, this);
    lv_timer_create(
        [](lv_timer_t* timer) { static_cast<App*>(lv_timer_get_user_data(timer))->frame(); }, 16,
        this);
    frame();
  }

  SetupWifi& setup_wifi() { return setup_.wifi; }
  Step setup_step() const { return setup_.step; }

  void setup_start(lv_obj_t* qr, ProviderOptions options = {}, bool demo = false) {
    setup_.profiles = options;
    setup_.demo = demo;
    setup_.selected = options.available ? ProviderId::Offline : provider_.id;
    options_ = options;
    screen_.navigation = {};
    setup_qr_ = qr;
    setup_.step = Step::Waiting;
    setup_changed();
  }

  void setup_status(bool portal, bool joining, bool retry) {
    if (setup_.status(portal, joining, retry))
      setup_changed();
  }

  void setup_link(const char* address) {
    if (setup_.link(address, assistant_.online()))
      setup_changed();
  }

  void preview_pair(ProviderId id) {
    if (!setup_.demo)
      return;
    if (setup_.choose(id))
      execute(Action::Pair);
    if (setup_.step == Step::Link && id == setup_.selected)
      connected(true);
  }

  void setup_expired() {
    if (setup_.expire())
      setup_changed();
  }

  // The tunnel can be ready before Assist pairs. Never infer one from the other.
  void set_tailnet_ip(std::string_view ip) {
    network_detail_.clear();
    if (!ip.empty() && ip != "0.0.0.0")
      network_detail_.assign("Tailscale ").append(ip);
    if (page() == Page::Info)
      screen_.redraw();
  }

  const char* device_label() const {
    return network_detail_.empty() ? device : network_detail_.c_str();
  }

  void connected(bool online) {
    if (!online && conversation.open())
      forget();
    metrics.connection(online);
    if (setup_.connection(online)) {
      if (online && setup_.profiles.available && !setup_.demo)
        prefs_.prefer(setup_.selected);
      setup_changed();
    }
    dispatch(assistant_.connect(online, lv_tick_get()));
    screen_.redraw();
  }
  bool watching() const { return assistant_.watching(); }
  bool wake_enabled() const { return prefs_.wake_enabled; }
  void toggle_wake() {
    if (prefs_.wake_available && !setup_.active())
      set_wake(!wake_enabled());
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
    if (assistant_.active()) {
      screen_.acknowledge();
      if (on_forget) {
        conversation.complete(lv_tick_get());
        screen_.redraw();
      }
    }
    assistant_.stop_watch(lv_tick_get());
    assistant_.progress(State::Idle, lv_tick_get());
  }
  void failed() {
    forget();
    if (watching() || assistant_.active())
      metrics.fail();
    if (watching()) {
      set_wake(false);
      ESP_LOGW("mimo", "Wake word disabled. Check the voice provider.");
      return;
    }
    assistant_.progress(State::Error, lv_tick_get());
  }
  void set_amplitude(float level) { screen_.set_amplitude(level); }
  bool is_speaking() const { return state() == State::Speaking; }
  State state() const { return assistant_.state(); }
  Page page() const { return screen_.navigation.page(); }
  Language language() const { return prefs_.locale.language; }
  const Appearance& style() const { return prefs_.style; }
  const Settings& settings() const { return prefs_.settings; }

  void preview(State state) {
    if (setup_.active())
      return;
    navigate(Page::Face);
    assistant_.preview(state, lv_tick_get());
  }

  void tap() {
    if (tools.plan.ringing() && !setup_.active()) {
      tools.dismiss(lv_tick_get());
      return screen_.redraw();
    }
    if (screen_.mounted() && !setup_.active())
      dispatch(assistant_.tap(lv_tick_get()));
  }

  void navigate(Page next) {
    if (setup_.active())
      return;
    const auto now = lv_tick_get();
    assistant_.activity(now);
    if (screen_.navigation.go(next, now)) {
      if (next == Page::Clock)
        tools.menu();
      controls_.cancel();
      screen_.redraw();
      prefs_.commit();
    }
  }

private:
  void select_provider(ProviderId id, bool remember) {
    if (!on_select || !options_.contains(id))
      return;
    connected(false); // Stop the previous turn or wake stream before handing off.
    use_provider(options_.resolve(id));
    if (remember)
      prefs_.prefer(id);
    on_select(id);
  }

  void set_wake(bool enabled) {
    prefs_.set_wake(enabled);
    if (!enabled)
      dispatch(assistant_.stop_watch(lv_tick_get()));
    screen_.redraw();
  }

  void setup_changed() {
    if (setup_.active())
      dispatch(assistant_.stop_watch(lv_tick_get()));
    controls_.cancel();
    setup_input_.cancel();
    assistant_.activity(lv_tick_get());
    SetupView::update_qr(setup_qr_, setup_);
    screen_.redraw();
  }

  void forget() {
    conversation.clear();
    if (on_forget)
      on_forget();
    screen_.redraw();
  }

  void end_conversation(uint32_t now) {
    // A wake subscription may already have sent the previous ID to Assist.
    if (watching())
      dispatch(assistant_.stop_watch(now));
    else
      forget();
  }

  void dispatch(Command command) {
    if (command == Command::Start)
      metrics.start(lv_tick_get());
    if (command == Command::Stop)
      metrics.cancel();
    if (on_command && command != Command::None)
      on_command(command);
    if (command == Command::Stop)
      forget();
  }

  void apply() {
    sleeping_ = state() == State::Sleeping;
    if (on_settings)
      on_settings(settings(), sleeping_);
  }

  void frame() {
    const auto now = lv_tick_get();
    auto& nav = screen_.navigation;
    metrics.sample(now,
                   page() == Page::Face && !sleeping_ && !setup_.active() && nav.offset() == 0);
    assistant_.tick(now, controls_.down() || setup_.active() ? 0 : settings().sleep_ms());
    if (setup_.active()) {
      screen_.refresh_setup(now, setup_.step, setup_input_.holding());
      return;
    }
    if (!assistant_.active() && conversation.expired(now) && !controls_.down())
      end_conversation(now);
    if (tools.tick(now, standby)) {
      controls_.cancel();
      if (assistant_.active())
        dispatch(assistant_.tap(now));
      screen_.redraw();
    }
    if (tools.plan.ringing())
      assistant_.activity(now);
    dispatch(assistant_.watch(wake_enabled() && !tools.plan.ringing(), now));
    if (sleeping_ != (state() == State::Sleeping)) {
      if (state() == State::Sleeping)
        nav.go(Page::Face, now);
      apply();
    }
    screen_.refresh(now, conversation.open());
  }

  void handle(lv_event_t* event) {
    if (lv_event_get_code(event) == LV_EVENT_DRAW_MAIN) {
      auto* layer = lv_event_get_layer(event);
      if (setup_.active())
        SetupView::draw(Paint(layer, 0), setup_, setup_input_, lv_tick_get(), prefs_.locale);
      else
        screen_.draw(layer, controls_.dragging(),
                     {device_label(), provider_.label(), can_switch(), on_reset != nullptr,
                      prefs_.wake_available, wake_enabled()});
      return;
    }
    const auto point = Screen::pointer(event);
    if (!point)
      return;
    if (setup_.active())
      return execute(setup_input_.handle(*point, setup_, assistant_.online(), on_reset != nullptr));
    if (tools.plan.ringing()) {
      tools.alert_input(*point);
      return screen_.redraw();
    }
    if (point->phase == Phase::Press && screen_.navigation.sliding())
      return;
    const bool release = point->phase == Phase::Release && controls_.down();
    execute(controls_.handle(*point, page(), prefs_.settings, prefs_.style), point->x, point->y);
    if (release) {
      if (state() != State::Sleeping)
        assistant_.activity(point->now);
      prefs_.commit();
    }
  }

  void execute(Action action, int x = 0, int y = 0) {
    auto& s = prefs_.settings;
    switch (action) {
    case Action::None:
      return;
    case Action::Talk:
      if (state() == State::Idle && conversation.open() && Conversation::hit(x, y))
        return end_conversation(lv_tick_get());
      return tap();
    case Action::Home:
      return navigate(Page::Face);
    case Action::Settings:
      return navigate(Page::Settings);
    case Action::Style:
      return navigate(Page::Style);
    case Action::Info:
      if (page() == Page::Clock && !tools.back())
        return screen_.redraw();
      return navigate(Page::Info);
    case Action::Clock:
      return navigate(Page::Clock);
    case Action::Detail:
      if (page() == Page::Clock)
        tools.tap(x, y, lv_tick_get(), prefs_, standby);
      break;
    case Action::Metrics:
      return navigate(Page::Metrics);
    case Action::Provider:
      if (can_switch())
        select_provider(options_.next(provider_.id), true);
      return;
    case Action::Wake:
      return toggle_wake();
    case Action::DeviceButton:
      if (!on_reset || assistant_.active())
        return navigate(Page::Settings);
      setup_.confirm_reset();
      return setup_changed();
    case Action::Pair:
      if (setup_.demo)
        use_provider({setup_.selected, false});
      else
        select_provider(setup_.selected, false);
      return setup_changed();
    case Action::ChooseAgain:
      setup_.step = Step::Choose;
      if (on_select)
        on_select(ProviderId::Offline);
      use_provider({});
      connected(false);
      return setup_changed();
    case Action::SetupChanged:
      return setup_changed();
    case Action::Restart:
      if (on_restart)
        on_restart();
      return;
    case Action::Erase:
      if (on_reset)
        on_reset();
      return;
    case Action::Language:
      prefs_.toggle_language();
      if (setup_.active())
        return setup_changed();
      break;
    case Action::Dial:
      prefs_.next_dial();
      break;
    case Action::Mute:
      s.muted = !s.muted;
      if (s.muted && conversation.open() && !assistant_.active() && !watching())
        forget();
      dispatch(assistant_.mute(s.muted, lv_tick_get()));
      apply();
      break;
    case Action::Timeout:
      s.timeout = (s.timeout + 1) % Settings::seconds.size();
      apply();
      break;
    case Action::Apply:
      apply();
      break;
    case Action::Redraw:
      break;
    }
    screen_.redraw();
  }

  ProviderOptions options_;
  VoiceProfile provider_;
  std::string network_detail_;
  UserPreferences prefs_;
  Assistant assistant_;
  Onboarding setup_;
  SetupInput setup_input_;
  lv_obj_t* setup_qr_ = nullptr;
  Controls controls_;
  Screen screen_{prefs_, assistant_, standby, metrics, tools};
  bool sleeping_ = false;
};

inline App app;

} // namespace mimo
