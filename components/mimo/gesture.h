#pragma once

#include <cstdint>
#include <cstdlib>

namespace mimo {

enum class Phase { Press, Move, Release, Lost };

struct Pointer {
  Phase phase;
  int x, y;
  uint32_t now;
};

enum class Gesture { None, Tap, Left, Right };

// Both input handlers describe the requested effect. Only App may execute it.
enum class Action {
  None,
  Redraw,
  Apply,
  Talk,
  Home,
  Settings,
  Info,
  Style,
  Metrics,
  Clock,
  Detail,
  Provider,
  Language,
  Mute,
  Timeout,
  Wake,
  DeviceButton,
  Dial,
  Pair,
  ChooseAgain,
  SetupChanged,
  Restart,
  Erase
};

class Touch {
public:
  static bool inside(int x, int y) {
    const int dx = x - 233, dy = y - 233;
    return dx * dx + dy * dy <= 233 * 233;
  }

  void press(int x, int y, uint32_t now) {
    down = inside(x, y);
    start_x = x;
    start_y = y;
    start_ms_ = now;
    moved_ = false;
  }

  void move(int x, int y) {
    if (std::abs(x - start_x) > 14 || std::abs(y - start_y) > 14)
      moved_ = true;
  }

  bool moved() const { return moved_; }

  Gesture release(int x, int y, uint32_t now) {
    if (!down)
      return Gesture::None;
    down = false;
    move(x, y);
    const int dx = x - start_x;
    if (std::abs(dx) >= 60 && std::abs(dx) > std::abs(y - start_y) * 3 / 2)
      return dx < 0 ? Gesture::Left : Gesture::Right;
    if (!moved_ && now - start_ms_ < 650 && inside(x, y))
      return Gesture::Tap;
    return Gesture::None;
  }

  int start_x = 0, start_y = 0;
  bool down = false;

private:
  uint32_t start_ms_ = 0;
  bool moved_ = false;
};

} // namespace mimo
