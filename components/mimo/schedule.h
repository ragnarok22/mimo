#pragma once

#include "standby.h"
#include <array>
#include <cstdint>

namespace mimo {

// Relative time uses tick deltas. Changing the wall clock cannot move a deadline.
class LocalTimer {
public:
  bool running() const { return running_; }
  bool pending() const { return remaining_ != 0; }
  unsigned seconds() const { return (remaining_ + 999) / 1000; }
  unsigned total() const { return total_; }

  void start(unsigned seconds, uint32_t now) {
    if (seconds == 0 || seconds >= 86400)
      return;
    total_ = seconds;
    remaining_ = seconds * 1000;
    running_ = true;
    last_ = now;
  }
  void cancel() { *this = {}; }
  void resume(uint32_t now) {
    if (pending() && !running_) {
      last_ = now;
      running_ = true;
    }
  }
  bool tick(uint32_t now) {
    if (!running_)
      return false;
    remaining_ -= std::min(now - last_, remaining_);
    last_ = now;
    running_ = remaining_ != 0;
    return !running_;
  }
  void pause() { running_ = false; }

private:
  uint32_t remaining_ = 0, last_ = 0;
  unsigned total_ = 0;
  bool running_ = false;
};

// Persistent record. Runtime deadlines and ring state never go to flash.
struct AlarmSettings {
  static constexpr size_t slots = 3;
  std::array<uint16_t, slots> minutes{420, 480, 540};
  uint8_t enabled = 0, sound = 1;
  bool valid() const {
    return sound <= 1 && enabled < (1U << slots) &&
           std::all_of(minutes.begin(), minutes.end(), [](auto v) { return v < 1440; });
  }
  bool armed(size_t i) const { return enabled & (1U << i); }
  bool operator==(const AlarmSettings&) const = default;
};
static_assert(sizeof(AlarmSettings) == 8);

struct Notice {
  bool alarm;
  unsigned slot;
};

class Schedule {
public:
  static constexpr auto slots = AlarmSettings::slots;
  AlarmSettings alarms;
  std::array<LocalTimer, slots> timers;

  bool ringing() const { return pending_ != 0; }
  Notice current() const {
    for (unsigned i = 0; i < slots * 2; ++i)
      if (pending_ & (1U << i))
        return {i >= slots, static_cast<unsigned>(i % slots)};
    return {};
  }

  void set_alarm(size_t i, uint16_t minute, bool enable, Clock time) {
    if (i >= slots || minute >= 1440)
      return;
    alarms.minutes[i] = minute;
    if (enable)
      alarms.enabled |= 1U << i;
    else
      alarms.enabled &= ~(1U << i);
    snoozes_[i].cancel();
    // Arming at the current minute schedules the next occurrence.
    fired_[i] = time.valid() && time.hour * 60 + time.minute == minute ? date(time) : 0;
  }
  bool snoozed(size_t i) const { return snoozes_[i].pending(); }

  void dismiss(uint32_t now, bool snooze = false) {
    if (!ringing())
      return;
    const auto item = current();
    pending_ &= ~(1U << (item.slot + (item.alarm ? slots : 0)));
    if (snooze && item.alarm)
      snoozes_[item.slot].start(300, now);
  }

  bool poll(uint32_t now, Clock time) {
    const auto before = pending_;
    for (size_t i = 0; i < slots; ++i) {
      if (timers[i].tick(now))
        pending_ |= 1U << i;
      if (!alarms.armed(i))
        continue;
      const bool due = time.valid() && time.hour * 60 + time.minute == alarms.minutes[i] &&
                       fired_[i] != date(time);
      if (due)
        fired_[i] = date(time);
      if (snoozes_[i].tick(now) || due)
        pending_ |= 1U << (slots + i);
    }
    return before != pending_;
  }

  Countdown nearest(Countdown remote) const {
    for (const auto& timer : timers) {
      if (!timer.running())
        continue;
      if (!remote.count || timer.seconds() < remote.remaining) {
        remote.remaining = timer.seconds();
        remote.total = timer.total();
      }
      ++remote.count;
    }
    return remote;
  }

private:
  static int date(Clock c) { return c.year * 10000 + c.month * 100 + c.day; }
  std::array<int, slots> fired_{};
  std::array<LocalTimer, slots> snoozes_;
  unsigned pending_ = 0;
};
} // namespace mimo
