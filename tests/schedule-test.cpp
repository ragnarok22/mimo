#include "mimo/chime.h"
#include "mimo/schedule-editor.h"
#include <cassert>
#include <cstdio>

using namespace mimo;

static void relative_time() {
  Schedule plan;
  auto& timer = plan.timers[0];
  timer.start(0, 0);
  assert(!timer.pending());
  timer.start(2, 0);
  timer.start(3, UINT32_MAX - 499);
  assert(!plan.poll(500, {}) && timer.seconds() == 2);
  timer.pause();
  assert(!plan.poll(5500, {}) && timer.seconds() == 2);
  timer.resume(6000);
  plan.timers[1].start(5, 6000);
  assert(plan.nearest({1, 10, 1}) == (Countdown{1, 10, 3}));
  assert(plan.nearest({9, 9, 1}) == (Countdown{2, 3, 3}));
  assert(!plan.poll(7999, {}) && timer.seconds() == 1);
  assert(plan.poll(8000, {}) && plan.ringing() && !plan.current().alarm);
  plan.dismiss(8001);
  assert(!plan.ringing() && !timer.running());
  plan.timers[1].cancel();
  assert(!plan.poll(60000, {}));
}

static void wall_time() {
  Schedule plan;
  constexpr Clock noon{12, 0, 31, 12, 2026};
  constexpr Clock tomorrow{12, 0, 1, 1, 2027};
  plan.set_alarm(0, 720, true, noon);
  plan.set_alarm(1, 720, true, {});
  assert(!plan.poll(0, {})); // Wait for sync.
  assert(plan.poll(10, noon) && plan.current().alarm && plan.current().slot == 1);
  plan.dismiss(12, true);
  assert(plan.snoozed(1) && !plan.poll(300011, noon));
  assert(plan.poll(300012, {}) && !plan.snoozed(1));
  plan.dismiss(300013);
  assert(!plan.poll(600000, noon)); // Repeated local minute.
  assert(plan.poll(610000, tomorrow));
  assert(plan.current().slot == 0);
  plan.dismiss(610001);
  assert(plan.current().slot == 1);
  plan.dismiss(610002, true);
  plan.set_alarm(1, 720, false, tomorrow);
  assert(!plan.poll(1000000, {}) && !plan.ringing());
  assert(plan.alarms.valid());
  plan.alarms.minutes[0] = 1440;
  assert(!plan.alarms.valid());
}

static void edit() {
  Schedule plan;
  ScheduleEditor editor;
  editor.open(Tool::Timer, 0, plan);
  editor.tap(126, 284, 0, {}, plan);
  assert(editor.draft == 23 * 3600 + 300);
  editor.tap(126, 170, 0, {}, plan);
  assert(editor.draft == 300);
  editor.tap(129, 116, 0, {}, plan);
  assert(editor.slot == 2);
  editor.open(Tool::Alarm, 2, plan);
  editor.tap(291, 284, 0, {}, plan);
  assert(editor.draft == 599 && plan.alarms.minutes[2] == 540);
  assert(editor.tap(160, 349, 0, {}, plan) == Edit::Persist && plan.alarms.armed(2));
  assert(editor.tap(310, 349, 0, {}, plan) == Edit::Persist && !plan.alarms.armed(2));
}

static void chime() {
  struct Speaker {
    bool idle = false;
    unsigned written = 0, stops = 0;
    bool is_stopped() const { return idle; }
    void stop() { ++stops; }
    unsigned play(const uint8_t*, unsigned length, int) {
      const auto n = std::min(length, 200U);
      written += n;
      return n;
    }
  } output;
  SpeakerChime bell;
  assert(!bell.tick(output, true, 0) && !output.written);
  output.idle = true;
  for (unsigned i = 1; i < 50; ++i)
    bell.tick(output, true, i * 20);
  assert(output.written == Chime::samples * 2);
  bell.tick(output, false, 1200);
  bell.tick(output, false, 1400);
  assert(output.stops == 1);
  static_assert(Chime::sample(0) == 0 && Chime::sample(Chime::samples - 1) == 0);
}

int main() {
  relative_time();
  wall_time();
  edit();
  chime();
  std::puts("Local schedule checks passed");
}
