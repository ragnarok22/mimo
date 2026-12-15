#pragma once

#include <array>
#include <cstdint>

namespace mimo {

enum class Theme : uint8_t { Mimo, Kodor, Pixy };

struct Appearance {
  Theme theme = Theme::Mimo;
  uint8_t selected = 0;
  std::array<uint8_t, 5> hues{127, 151, 190, 238, 27};

  int hue() const { return hues[selected] * 359 / 255; }
  bool valid() const { return theme <= Theme::Pixy && selected < hues.size(); }
  bool operator==(const Appearance&) const = default;
};

} // namespace mimo
