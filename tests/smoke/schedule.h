#pragma once
#include "scenario.h"

namespace mimo::smoke {

inline void schedule(Scenario& s) {
  s.capture("clock-menu");
  s.tap(233, 338); // Silent alerts
  s.tap(233, 208);
  s.capture("timer-editor");
  s.tap(233, 349);
  s.tap(159, 349);
  s.then([] {
    const auto& timer = app.tools.plan.timers[0];
    check(timer.pending() && !timer.running(), "pause timer");
  });
  s.tap(159, 349);
  s.then([] { check(app.tools.plan.timers[0].running(), "resume timer"); });
  s.tap(307, 349);
  s.then([] {
    check(!app.tools.plan.timers[0].pending(), "cancel timer");
    app.connected(false);
    app.tools.plan.timers[0].start(1, lv_tick_get());
  });
  s.until([] { return app.tools.plan.ringing(); }, "local timer while disconnected");
  s.wait(80);
  s.capture("timer-alert");
  s.tap(233, 324);
  s.then([] {
    check(!app.tools.plan.ringing() && !voice.running(), "dismiss without voice");
    app.connected(true);
  });
  s.tap(122, 65);
  s.tap(233, 273);
  s.tap(337, 116);
  s.tap(291, 170);
  s.tap(159, 349);
  s.capture("daily-alarm");
  s.until(
      [] {
        check(app.tools.plan.alarms.armed(1), "arm second alarm");
        // Hold the due minute across a frame even if the platform syncs concurrently.
        app.standby.set_time({8, 1, 12, 5, 2040});
        return app.tools.plan.ringing();
      },
      "alarm rings");
  s.tap(233, 249);
  s.then([] {
    check(app.tools.plan.snoozed(1) && !app.tools.plan.ringing(), "snooze contact");
    // Leave flash intact for the restart test, isolate the rest of the scenario from real time.
    app.tools.plan = {};
  });
  s.tap(122, 65);
}
} // namespace mimo::smoke
