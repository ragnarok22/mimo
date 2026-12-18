#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace mimo {

// 200 ms, 16 kHz signed mono. A short ramp at both ends avoids clicks.
struct Chime {
  static constexpr unsigned samples = 3200;
  static constexpr unsigned repeat_ms = 2000;
  static constexpr int16_t sample(unsigned i) {
    constexpr int16_t wave[]{0, 2781,  5290,  7281,  8560,  9000,  8560,  7281,  5290,  2781,
                             0, -2781, -5290, -7281, -8560, -9000, -8560, -7281, -5290, -2781};
    const auto gain = std::min({160U, i, samples - 1 - i});
    return static_cast<int16_t>(wave[i % 20] * static_cast<int>(gain) / 160);
  }
};

// Only the ESPHome adapter uses the shared I2S speaker. Retry short writes
// without blocking the display loop or touching audio owned by a voice turn.
class SpeakerChime {
public:
  template <typename Speaker> bool tick(Speaker& output, bool enabled, uint32_t now) {
    if (!enabled) {
      if (owned_)
        output.stop();
      owned_ = false;
      return false;
    }
    if (!owned_) {
      if (!output.is_stopped())
        return false;
      owned_ = true;
      started_ = now;
      cursor_ = 0;
    }
    if (now - started_ >= Chime::repeat_ms) {
      cursor_ = 0;
      started_ = now;
    }
    if (cursor_ < Chime::samples) {
      std::array<int16_t, 400> block;
      const auto n = std::min<unsigned>(block.size(), Chime::samples - cursor_);
      for (unsigned i = 0; i < n; ++i)
        block[i] = Chime::sample(cursor_ + i);
      cursor_ += output.play(reinterpret_cast<const uint8_t*>(block.data()), 2 * n, 0) / 2;
    }
    return cursor_ < Chime::samples || !output.is_stopped();
  }

private:
  bool owned_ = false;
  unsigned cursor_ = 0;
  uint32_t started_ = 0;
};
} // namespace mimo
