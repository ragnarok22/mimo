#pragma once
#include <algorithm>
#include <cstdint>
#include <ctime>

namespace mimo {

struct Clock {
  int hour = -1, minute = 0, day = 0, month = 0, year = 0;
  bool valid() const {
    return hour >= 0 && hour < 24 && minute >= 0 && minute < 60 && day >= 1 && day <= 31 &&
           month >= 1 && month <= 12;
  }
  bool operator==(const Clock&) const = default;
};

// Quarter hours also cover regions such as Nepal. The automatic setting
// preserves the platform's local calendar and its daylight-saving rules.
struct Zone {
  static constexpr int8_t automatic = 127;
  int8_t quarters = automatic;

  bool valid() const { return quarters == automatic || (quarters >= -48 && quarters <= 56); }
  bool fixed() const { return valid() && quarters != automatic; }
  void adjust(int delta) {
    quarters = static_cast<int8_t>(std::clamp((fixed() ? quarters : 0) + delta, -48, 56));
  }
  bool operator==(const Zone&) const = default;
};

struct ClockSample {
  std::time_t epoch = 0;
  Clock local;

  Clock at(Zone zone) const {
    if (epoch < 1577836800) // Ignore a cold boot before synchronization.
      return {};
    if (!zone.fixed())
      return local;
    const std::time_t shifted = epoch + zone.quarters * 900;
    std::tm parts{};
    if (!gmtime_r(&shifted, &parts))
      return {};
    return {parts.tm_hour, parts.tm_min, parts.tm_mday, parts.tm_mon + 1, parts.tm_year + 1900};
  }
};
} // namespace mimo
