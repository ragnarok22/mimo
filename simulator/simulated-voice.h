#pragma once

#include "mimo/assistant.h"
#include <algorithm>
#include <cmath>

namespace mimo {

class SimulatedVoice {
public:
  void start(uint32_t now) {
    start_ = now;
    running_ = true;
  }
  void stop() { running_ = false; }
  bool running() const { return running_; }

  State phase(uint32_t now) const {
    const uint32_t age = now - start_;
    if (!running_ || age >= 7900)
      return State::Idle;
    if (age < 2600)
      return State::Listening;
    if (age < 4400)
      return State::Thinking;
    return State::Speaking;
  }

  static float amplitude(uint32_t now) {
    // Short syllables, a slower envelope and rests between phrases.
    const float t = (now % 3200) / 1000.0f;
    const float syllables = 0.57f + 0.44f * std::sin(29 * t) + 0.24f * std::sin(41 * t);
    const float envelope = 0.68f + 0.47f * std::sin(5 * t);
    if ((t > 1.2f && t < 1.48f) || t > 2.9f)
      return 0;
    return std::clamp(syllables * envelope, 0.0f, 1.0f);
  }

private:
  uint32_t start_ = 0;
  bool running_ = false;
};

} // namespace mimo
