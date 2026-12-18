#pragma once

#include "clock-editor.h"
#include "gesture.h"
#include "schedule-editor.h"
#include "user-preferences.h"

namespace mimo {

// Coordinates local time, user edits and provider countdowns. Neither the
// scheduler nor its storage depends on the selected voice adapter.
class TimeTools {
public:
  ClockEditor zone;
  ClockSample sample;
  Schedule plan;
  ScheduleEditor editor;
  Countdown remote;
  bool editing_zone = false;

  void menu() {
    editing_zone = false;
    editor.tool = Tool::Menu;
  }

  bool back() {
    if (!editing_zone && editor.tool == Tool::Menu)
      return true;
    menu();
    return false;
  }

  void tap(int x, int y, uint32_t now, UserPreferences& prefs, Standby& standby) {
    if (editing_zone) {
      if (zone.tap(x, y)) {
        prefs.set_zone(zone.draft);
        standby.set_time(sample.at(prefs.zone));
        menu();
      }
      return;
    }
    switch (editor.tap(x, y, now, standby.clock, plan)) {
    case Edit::Zone:
      editing_zone = true;
      zone.draft = prefs.zone;
      break;
    case Edit::Persist:
      prefs.save_alarms(plan.alarms);
      break;
    case Edit::None:
      break;
    }
  }

  bool tick(uint32_t now, Standby& standby) {
    const bool alert = plan.poll(now, standby.clock);
    if (alert) {
      since_ = now;
      touch_.down = false;
    }
    standby.set_timer(plan.nearest(remote));
    return alert;
  }

  bool audible(uint32_t now) const {
    return plan.ringing() && plan.alarms.sound && now - since_ < 60000;
  }

  void dismiss(uint32_t now, bool snooze = false) {
    plan.dismiss(now, snooze);
    since_ = now;
    touch_.down = false;
  }

  void alert_input(Pointer point) {
    const auto [phase, x, y, now] = point;
    if (phase == Phase::Press)
      touch_.press(x, y, now);
    else if (phase == Phase::Lost)
      touch_.down = false;
    else if (phase == Phase::Move)
      touch_.move(x, y);
    else if (touch_.release(x, y, now) == Gesture::Tap && std::abs(x - 233) <= 125) {
      if (std::abs(y - 324) <= 29)
        dismiss(now);
      else if (plan.current().alarm && std::abs(y - 249) <= 29)
        dismiss(now, true);
    }
  }

private:
  Touch touch_;
  uint32_t since_ = 0;
};
} // namespace mimo
