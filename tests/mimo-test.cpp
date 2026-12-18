#include "mimo/conversation.h"
#include "mimo/voice-driver.h"
#include <cassert>
#include <cstdio>

using namespace mimo;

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

int main() {
  Conversation chat;
  assert(!chat.open());
  chat.complete(UINT32_MAX - 500);
  assert(!chat.expired(119498) && chat.expired(119499));
  chat.complete(120000);
  assert(!chat.expired(120001));
  chat.clear();
  assert(!chat.open() && !chat.expired(500000));
  interaction();
  privacy_and_sleep();
  wake_word();
  microphone_handoff();
  std::puts("Mimo assistant checks passed");
}
