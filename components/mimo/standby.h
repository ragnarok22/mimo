#pragma once

#include "language.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace mimo {

enum class Dial : uint8_t { Digital, Analog, Face };

struct Clock {
  int hour = -1, minute = 0, day = 0, month = 0;
  bool valid() const {
    return hour >= 0 && hour < 24 && minute >= 0 && minute < 60 && day >= 1 && day <= 31 &&
           month >= 1 && month <= 12;
  }
  bool operator==(const Clock&) const = default;
};

struct Countdown {
  unsigned remaining = 0, total = 0, count = 0;
  bool operator==(const Countdown&) const = default;

  template <typename Timers> static Countdown next(const Timers& timers) {
    Countdown result;
    for (const auto& timer : timers) {
      if (!timer.is_active || !timer.seconds_left)
        continue;
      if (!result.count || timer.seconds_left < result.remaining) {
        result.remaining = timer.seconds_left;
        result.total = std::max(timer.total_seconds, timer.seconds_left);
      }
      ++result.count;
    }
    return result;
  }
};

class Standby {
public:
  static const char* label(Dial dial, Locale t) {
    switch (dial) {
    case Dial::Analog:
      return t("Analog", "Analógico");
    case Dial::Face:
      return t("Face", "Cara");
    default:
      return "Digital";
    }
  }

  void cards(std::string_view alarm, std::string_view weather, std::string_view home,
             uint32_t now) {
    details_ = {compact(alarm), compact(weather), compact(home)};
    received_ = now;
    dirty_ = true;
  }

  void set_time(Clock time) {
    if (time != clock) {
      clock = time;
      dirty_ = true;
    }
  }
  void set_timer(Countdown value) {
    if (value != timer) {
      timer = value;
      dirty_ = true;
    }
  }
  void finished(uint32_t now) {
    bell_ = now;
    ringing = true;
    dirty_ = true;
  }

  bool update(uint32_t now, bool visible) {
    if (ringing && now - bell_ >= 12000) {
      ringing = false;
      dirty_ = true;
    }
    if (now - received_ >= 3600000)
      cards("", "", "", now);
    const auto station = now / 12000;
    if (station != rotation_) {
      rotation_ = station;
      dirty_ = true;
    }
    // Fade to black at the crossover. Reversing mid-transition retraces the same frames.
    const float step = std::min<uint32_t>(now - last_, 64) / 420.0f;
    last_ = now;
    const auto prev = mix;
    mix = std::clamp(mix + (visible ? step : -step), 0.0f, 1.0f);
    bool redraw = prev != mix || (dirty_ && mix > 0);
    dirty_ = false;
    return redraw;
  }

  std::string_view detail(Locale t, char* out, size_t capacity) const {
    static constexpr size_t n = 3;
    for (size_t i = 0; i < n; ++i) {
      const auto slot = (rotation_ + i) % n;
      if (!details_[slot].empty()) {
        const char* label[] = {t("Alarm", "Alarma"), t("Weather", "Tiempo"), t("Home", "Casa")};
        std::snprintf(out, capacity, "%s   %s", label[slot], details_[slot].c_str());
        return out;
      }
    }
    return {};
  }

  // Vary both axes at minute boundaries even without a time source.
  int dx() const { return (static_cast<int>((rotation_ / 5) % 5) - 2) * 3; }
  int dy() const { return (static_cast<int>((rotation_ / 5) % 7) - 3) * 2; }
  Clock clock;
  Countdown timer;
  float mix = 0;
  bool ringing = false;

private:
  // Bound text to one line and avoid splitting a UTF-8 character at the limit.
  static std::string compact(std::string_view input) {
    size_t len = 0;
    for (unsigned glyphs = 0; len < input.size() && glyphs < 14; ++glyphs) {
      if (static_cast<unsigned char>(input[len]) < 32)
        break;
      do {
        ++len;
      } while (len < input.size() && len < 56 && (input[len] & 0xC0) == 0x80);
    }
    return std::string(input.substr(0, len));
  }
  uint32_t received_ = 0, rotation_ = 0, bell_ = 0, last_ = 0;
  std::array<std::string, 3> details_;
  bool dirty_ = false;
};

} // namespace mimo
