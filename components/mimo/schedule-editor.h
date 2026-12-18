#pragma once

#include "schedule.h"
#include <cstdlib>

namespace mimo {

enum class Tool { Menu, Timer, Alarm };
enum class Edit { None, Zone, Persist };

class ScheduleEditor {
public:
  Tool tool = Tool::Menu;
  unsigned slot = 0;
  unsigned draft = 300;

  static constexpr int field_x(bool alarm, unsigned i) {
    return alarm ? 175 + 116 * i : 126 + 107 * i;
  }
  static constexpr int row(unsigned i) { return 143 + 65 * i; }

  void open(Tool next, unsigned index, const Schedule& plan) {
    tool = next;
    slot = index % Schedule::slots;
    draft = next == Tool::Alarm ? plan.alarms.minutes[slot] : presets_[slot];
  }

  Edit tap(int x, int y, uint32_t now, Clock time, Schedule& plan) {
    if (tool == Tool::Menu) {
      if (std::abs(x - 233) > 139)
        return Edit::None;
      if (std::abs(y - row(0)) <= 27)
        return Edit::Zone;
      if (std::abs(y - row(1)) <= 27)
        open(Tool::Timer, 0, plan);
      if (std::abs(y - row(2)) <= 27)
        open(Tool::Alarm, 0, plan);
      if (std::abs(y - row(3)) <= 27) {
        plan.alarms.sound ^= 1;
        return Edit::Persist;
      }
      return Edit::None;
    }
    if (std::abs(y - 116) <= 22) {
      if (std::abs(x - 129) <= 32)
        open(tool, slot + Schedule::slots - 1, plan);
      if (std::abs(x - 337) <= 32)
        open(tool, slot + 1, plan);
      return Edit::None;
    }
    auto& timer = plan.timers[slot];
    const bool alarm = tool == Tool::Alarm;
    const bool editable = alarm || !timer.pending();
    if (editable && (std::abs(y - 170) <= 22 || std::abs(y - 284) <= 22)) {
      for (unsigned i = 0; i < (alarm ? 2U : 3U); ++i) {
        if (std::abs(x - field_x(alarm, i)) > 40)
          continue;
        const unsigned unit = alarm ? (i == 0 ? 60 : 1) : (i == 0 ? 3600 : i == 1 ? 60 : 1);
        const unsigned range = i == 0 ? 24 : 60;
        const auto old = (draft / unit) % range;
        const auto value = (old + (y < 230 ? 1 : range - 1)) % range;
        draft = draft - old * unit + value * unit;
      }
    }
    if (std::abs(y - 349) > 26 || std::abs(x - 233) > 148)
      return Edit::None;
    if (alarm) {
      if (x >= 233) {
        if (!plan.alarms.armed(slot))
          return Edit::None;
        plan.set_alarm(slot, plan.alarms.minutes[slot], false, time);
      } else {
        plan.set_alarm(slot, draft, true, time);
      }
      return Edit::Persist;
    }
    if (!timer.pending()) {
      if (draft) {
        presets_[slot] = draft;
        timer.start(draft, now);
      }
    } else if (x >= 233) {
      timer.cancel();
    } else if (timer.running()) {
      timer.pause();
    } else {
      timer.resume(now);
    }
    return Edit::None;
  }

private:
  std::array<unsigned, Schedule::slots> presets_{300, 600, 900};
};
} // namespace mimo
