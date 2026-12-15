#pragma once

#include "language.h"
#include <array>
#include <cstdint>

namespace mimo {

struct Settings {
  uint8_t volume = 50;
  uint8_t brightness = 80;
  uint8_t motion = 75;
  uint8_t muted = 0;
  uint8_t timeout = 2;

  static constexpr std::array<unsigned, 5> seconds{30, 60, 300, 900, 0};
  const char* time_label(Locale t) const {
    const char* times[]{t("30 sec", "30 s"), "1 min", "5 min", "15 min", t("Never", "Nunca")};
    return times[timeout];
  }
  uint32_t sleep_ms() const { return seconds[timeout] * 1000; }
  bool valid() const {
    return volume <= 100 && brightness >= 10 && brightness <= 100 && motion <= 100 && muted <= 1 &&
           timeout < seconds.size();
  }
  bool operator==(const Settings&) const = default;
};

} // namespace mimo
