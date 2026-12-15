#include "mimo/animation.h"
#include "mimo/appearance.h"
#include "mimo/metrics.h"
#include "mimo/settings.h"
#include "mimo/standby.h"
#include "simulated-voice.h"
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

int main() {
  metrics_checks();
  standby_checks();
  simulation();
  interrupted_motion();
  Locale t;
  Settings s;
  s.timeout = 4;
  assert(std::strcmp(s.time_label(t), "Never") == 0);
  t.toggle();
  assert(std::strcmp(s.time_label(t), "Nunca") == 0);
  assert(std::strcmp(t.connection(false), "Sin conexión") == 0);
  t.toggle();
  assert(t.language == Language::English);
  std::puts("Mimo display checks passed");
}
