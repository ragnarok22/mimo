#pragma once

#include "local-clock.h"
#include <array>
#include <cstdlib>

namespace mimo {

struct ClockEditor {
  Zone draft;
  static constexpr std::array steps{-4, -1, 1, 4};
  static constexpr int center(int index) { return 104 + 86 * index; }

  // Only Save commits. Navigating away discards the draft.
  bool tap(int x, int y) {
    for (int i = 0; i < 4; ++i)
      if (std::abs(y - 240) <= 26 && std::abs(x - center(i)) <= 39)
        draft.adjust(steps[i]);
    if (std::abs(y - 305) <= 24 && std::abs(x - 233) <= 118)
      draft = {};
    return std::abs(y - 370) <= 26 && std::abs(x - 233) <= 108;
  }
};
} // namespace mimo
