#pragma once

#include <cstdint>

namespace mimo {

// Only session lifetime and UI state belong here. IDs stay inside the provider.
class Conversation {
public:
  uint32_t timeout_ms = 120000;

  void complete(uint32_t now) {
    open_ = true;
    last_ = now;
  }
  bool open() const { return open_; }
  bool expired(uint32_t now) const { return open_ && now - last_ >= timeout_ms; }
  void clear() { open_ = false; }
  static constexpr bool hit(int x, int y) { return x >= 142 && x <= 324 && y >= 387 && y <= 433; }

private:
  bool open_ = false;
  uint32_t last_ = 0;
};
} // namespace mimo
