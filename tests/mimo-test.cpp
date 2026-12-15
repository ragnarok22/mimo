#include "mimo/animation.h"
#include "mimo/appearance.h"
#include "mimo/gesture.h"
#include "mimo/metrics.h"
#include "mimo/onboarding.h"
#include "mimo/settings.h"
#include "mimo/standby.h"
#include "mimo/voice-driver.h"
#include "simulated-voice.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace mimo;

static void metrics_checks() {
  Metrics m;
  m.connection(false);
  m.connection(true);
  m.connection(false);
  m.connection(false);
  m.connection(true);
  assert(m.drops == 1 && m.reconnects == 1);
  m.start(UINT32_MAX - 250);
  m.mark(Mark::SpeechEnd, UINT32_MAX - 99);
  m.mark(Mark::Recognized, 0);
  m.mark(Mark::Recognized, 50);
  m.mark(Mark::Audio, 100);
  m.mark(Mark::Count, 150);
  m.finish(400);
  m.finish(420);
  assert(m.completed == 1 && m.elapsed == 651);
  assert(m.between(Mark::SpeechEnd, Mark::Recognized) == 100);
  assert(m.between(Mark::SpeechEnd, Mark::Audio) == 200);
  assert(!m.between(Mark::Intent, Mark::Answer));
  m.start(500);
  m.mark(Mark::SpeechEnd, 550);
  m.cancel();
  m.mark(Mark::Audio, 600);
  assert(!m.elapsed && m.cancelled == 1 && !m.between(Mark::SpeechEnd, Mark::Audio));
  m.start(700);
  m.fail();
  assert(m.errors == 1 && !m.elapsed);
  m.sample(0, true);
  for (int i = 0; i < 27; i++)
    m.rendered();
  assert(m.sample(1000, true) && m.fps == 27);
  m.sample(2000, false);
  assert(m.fps == 27);
}

static void standby_checks() {
  Standby s;
  assert(!s.clock.valid());
  s.set_time({0, 3, 1, 1});
  assert(s.clock.valid());
  struct Item {
    unsigned seconds_left, total_seconds;
    bool is_active;
  };
  const Item timers[] = {{3, 30, false}, {8, 60, true}, {5, 15, true}, {0, 1, true}};
  assert((Countdown::next(timers) == Countdown{5, 15, 2}));
  s.cards("07:30", "Nublado", "2 luces", 0);
  char out[96];
  assert(s.detail({}, out, sizeof(out)) == "Alarm   07:30");
  for (uint32_t i = 0; i <= 512; i += 16)
    s.update(i, true);
  assert(s.mix == 1 && !s.update(528, true));
  s.update(12000, true);
  assert(s.detail({Language::Spanish}, out, sizeof(out)) == "Tiempo   Nublado");
  s.update(3600000, true);
  assert(s.detail({}, out, sizeof(out)).empty());
  s.finished(UINT32_MAX - 500);
  s.update(750, false);
  assert(s.ringing && s.mix < 1);
  s.update(12500, false);
  assert(!s.ringing);
}

static void interaction() {
  Assistant a;
  a.begin(0, false);
  a.tick(1500, 0);
  assert(a.state() == State::Disconnected);
  assert(a.tap(1510) == Command::None);
  a.connect(true, 1600);
  assert(a.tap(1700) == Command::Start);
  assert(a.state() == State::Listening);
  a.progress(State::Thinking, 1800);
  a.progress(State::Speaking, 1900);
  a.progress(State::Thinking, 2000);
  assert(a.state() == State::Speaking);
  assert(a.tap(2100) == Command::Stop);
  a.progress(State::Speaking, 2200);
  a.progress(State::Error, 2250);
  assert(a.state() == State::Idle);

  a.tap(2300);
  assert(a.connect(false, 2400) == Command::Stop);
  a.progress(State::Idle, 2500);
  assert(a.state() == State::Disconnected);
  a.connect(true, 2600);
  a.tap(2700);
  a.progress(State::Error, 2800);
  a.progress(State::Idle, 2900);
  assert(a.state() == State::Error);
  a.tick(6900, 30000);
  assert(a.state() == State::Idle);
}

static void privacy_and_sleep() {
  Assistant a;
  a.begin(0, true);
  a.connect(true, 100);
  a.tick(1500, 10000);
  assert(a.state() == State::Muted);
  assert(a.tap(2000) == Command::None);
  a.mute(false, 3000);
  a.tap(4000);
  a.tick(18000, 10000);
  assert(a.state() == State::Listening);
  assert(a.mute(true, 19000) == Command::Stop);
  a.progress(State::Speaking, 20000);
  a.tick(30000, 10000);
  assert(a.state() == State::Sleeping);
  a.connect(false, 31000);
  assert(a.tap(32000) == Command::None && a.state() == State::Muted);
  a.mute(false, 33000);
  assert(a.state() == State::Disconnected);
  a.connect(true, UINT32_MAX - 900);
  a.tick(600, 1000);
  assert(a.state() == State::Sleeping);
  assert(a.tap(700) == Command::None && a.state() == State::Idle);
  a.tick(999999, 0);
  assert(a.state() == State::Idle);
}

static void wake_word() {
  Assistant a;
  a.begin(0, false);
  a.connect(true, 1);
  a.tick(1500, 0);
  assert(a.watch(false, 1500) == Command::None);
  assert(a.watch(true, 1501) == Command::Watch);
  assert(a.watch(true, 1502) == Command::None);
  a.tick(10000, 1000);
  assert(a.watching() && a.state() == State::Sleeping);
  a.detected(10001);
  assert(!a.watching() && a.state() == State::Listening);
  a.progress(State::Speaking, 11000);
  assert(a.watch(true, 11100) == Command::None);
  a.progress(State::Idle, 11200);
  assert(a.watch(true, 11201) == Command::None);
  assert(a.watch(true, 12000) == Command::Watch);
  assert(a.mute(true, 12001) == Command::Stop);
  a.detected(12002);
  assert(a.state() == State::Muted && !a.watching());
  assert(a.watch(true, 13000) == Command::None);
  a.mute(false, 13001);
  assert(a.watch(true, 13002) == Command::Watch);
  assert(a.connect(false, 13003) == Command::Stop);
  assert(a.watch(true, 14000) == Command::None);
  a.connect(true, 14001);
  assert(a.watch(true, 14002) == Command::Watch);
  assert(a.tap(14003) == Command::Start && !a.watching());
}

static void microphone_handoff() {
  struct Provider {
    bool running = false, wake = false, stopping = false;
    bool is_running() const { return running; }
    void request_stop() { stopping = true; }
    void set_use_wake_word(bool enabled) { wake = enabled; }
    void request_start(bool continuous, bool vad) {
      assert(!continuous && vad && !running);
      running = true;
    }
  } voice;
  VoiceDriver driver;
  driver.submit(Command::Watch, voice);
  assert(!driver.poll(voice) && voice.wake && voice.running);
  driver.submit(Command::Start, voice);
  assert(voice.stopping && !driver.poll(voice));
  voice.running = false;
  assert(!driver.poll(voice) && !voice.wake && voice.running);
  voice.running = false;
  assert(driver.poll(voice) && !driver.poll(voice));
  driver.submit(Command::Watch, voice);
  driver.submit(Command::Stop, voice);
  assert(!driver.poll(voice) && !voice.running);
}

static void gestures() {
  Touch t;
  t.press(10, 10, 0);
  assert(t.release(10, 10, 100) == Gesture::None);
  t.press(233, 233, 0);
  t.move(310, 233);
  assert(t.release(233, 233, 300) == Gesture::None);
  t.press(233, 233, 0);
  assert(t.release(90, 400, 300) == Gesture::None);
  t.press(350, 230, 0);
  assert(t.release(180, 265, 500) == Gesture::Left);
  t.press(100, 245, 0);
  assert(t.release(305, 260, 300) == Gesture::Right);
  t.press(233, 233, 0);
  assert(t.release(235, 240, 250) == Gesture::Tap);
  assert(t.release(235, 240, 250) == Gesture::None);
}

static void simulation() {
  SimulatedVoice voice;
  voice.start(UINT32_MAX - 200);
  assert(voice.phase(10) == State::Listening);
  assert(voice.phase(2700) == State::Thinking);
  assert(voice.phase(5000) == State::Speaking);
  assert(voice.phase(8500) == State::Idle);
  voice.start(9000);
  voice.stop();
  assert(voice.phase(12000) == State::Idle);

  Animation face;
  for (int t = 0; t < 500; t += 16)
    face.update(State::Speaking, t, 1, 1);
  assert(face.frame.open > 30);
  for (int t = 500; t < 1000; t += 16)
    face.update(State::Speaking, t, 1, 0);
  assert(face.frame.open < 1);

  Appearance style;
  assert(style.valid() && style.hue() == 178);
  style.selected = 5;
  assert(!style.valid());
  style.selected = 0;
  style.theme = static_cast<Theme>(3);
  assert(!style.valid());

  Settings settings;
  settings.timeout = 255;
  assert(!settings.valid());
}

static void interrupted_motion() {
  Animation face;
  for (uint32_t now = 0; now <= 3565; ++now)
    face.update(State::Idle, now, 1, 0);
  assert(face.frame.height <= 10);
  auto interrupt = [&](State next, uint32_t now) {
    const auto frame = face.frame;
    const auto dots = face.dots, cross = face.cross, sealed = face.sealed;
    face.update(next, now, 1, 1);
    assert(face.frame == frame && face.dots == dots && face.cross == cross &&
           face.sealed == sealed);
  };
  interrupt(State::Listening, 3581);
  uint32_t now = 3640;
  for (auto next : {State::Thinking, State::Error, State::Muted, State::Speaking, State::Idle}) {
    interrupt(next, now);
    now += 120;
    face.update(next, now, 1, 1);
    now += 16;
  }
  for (uint32_t t = 0; t < 20000; t += 16) {
    face.update(State::Idle, now + t, 0, 0);
    if (t >= 400)
      assert(face.frame == Expression{});
  }
  Animation spontaneous;
  for (int t = 0; t < 7100; t += 16)
    spontaneous.update(State::Idle, t, 1, 0);
  assert(spontaneous.frame.tilt > 12);
  face = spontaneous;
  interrupt(State::Listening, 7104);
  face.update(State::Listening, 7500, 1, 0);
  face.acknowledge();
  face.update(State::Idle, 7516, 1, 0);
  face.update(State::Idle, 7960, 1, 0);
  assert(face.frame.smile >= 22);
}

static void setup_credentials() {
  SetupWifi wifi;
  SetupWifi::Random bytes{3, 0, 42, 1};
  wifi.assign("Mimo ab1234", bytes);
  assert(std::strcmp(wifi.network, "Mimo-Cloudy42") == 0);
  assert(wifi.device == "Mimo ab1234");
  assert(wifi.passphrase.starts_with("Boop-"));
  const auto initial = wifi.passphrase;

  bytes[0] = 1;
  bytes[2] = 7;
  wifi.assign("Mimo ab1234", bytes);
  assert(std::strcmp(wifi.network, "Mimo-Boop07") == 0);
  assert(wifi.device == "Mimo ab1234" && wifi.passphrase == initial);
  for (size_t i = 4; i < bytes.size(); ++i) {
    bytes[i] = 255;
    wifi.assign("Mimo ab1234", bytes);
    assert(wifi.passphrase != initial);
    assert(std::strcmp(wifi.network, "Mimo-Boop07") == 0);
    bytes[i] = 0;
  }
  for (unsigned i = 0; i < 256; ++i) {
    bytes.fill(i);
    wifi.assign("Mimo ab1234", bytes);
    const std::string ssid(wifi.network);
    assert(ssid.starts_with("Mimo-"));
    assert(ssid.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ", 5) ==
           ssid.size() - 2);
    assert(ssid.find_last_not_of("0123456789") == ssid.size() - 3);
    assert(wifi.passphrase.size() <= 26 &&
           std::count(wifi.passphrase.begin(), wifi.passphrase.end(), '-') == 4);
    assert(wifi.passphrase.find_first_of(";:,\\") == std::string::npos);
  }
}

static void onboarding() {
  Onboarding o;
  o.status(true, false, false);
  assert(!o.active());
  o.step = Step::Waiting;
  o.status(true, false, false);
  assert(o.step == Step::Scan);
  o.status(true, true, false);
  assert(o.step == Step::Joining);
  o.status(true, false, true);
  assert(o.step == Step::Retry);
  o.link("10.0.0.9");
  assert(o.step == Step::Link);
  o.assist(true);
  o.assist(false);
  assert(o.step == Step::Link);
  o.step = Step::Expired;
  o.status(true, false, false);
  o.assist(true);
  assert(o.step == Step::Expired);
}

int main() {
  wake_word();
  microphone_handoff();
  Locale t;
  Settings s;
  s.timeout = 4;
  assert(std::strcmp(s.time_label(t), "Never") == 0);
  t.toggle();
  assert(std::strcmp(s.time_label(t), "Nunca") == 0);
  assert(std::strcmp(t.connection(false), "Sin conexión") == 0);
  t.toggle();
  assert(t.language == Language::English);
  setup_credentials();
  onboarding();
  interaction();
  privacy_and_sleep();
  gestures();
  metrics_checks();
  standby_checks();
  simulation();
  interrupted_motion();
  std::puts("Mimo logic checks passed");
}
