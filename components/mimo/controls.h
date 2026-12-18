#pragma once

#include "appearance.h"
#include "gesture.h"
#include "navigation.h"
#include "settings.h"
#include <algorithm>

namespace mimo {

enum class Slider { None, Volume, Brightness, Motion, Hue };

// Hit testing and slider positions share the same geometry with both settings views.
struct Tracks {
  static constexpr int left = 90, right = 376, hue_y = 246, motion_y = 326;
  static constexpr int row(int i) { return 137 + 72 * i; }
  static constexpr int theme_x(int i) { return 233 + (i - 1) * 108; }
  static constexpr int swatch_x(int i) { return 233 + (i - 2) * 64; }

  static Slider at(Page page, int x, int y) {
    if (x < left - 12 || x > right + 12)
      return Slider::None;
    if (page == Page::Settings) {
      if (std::abs(y - row(0)) <= 21)
        return Slider::Volume;
      if (std::abs(y - row(1)) <= 21)
        return Slider::Brightness;
    }
    if (page == Page::Style) {
      if (std::abs(y - hue_y) <= 24)
        return Slider::Hue;
      if (std::abs(y - motion_y) <= 24)
        return Slider::Motion;
    }
    return Slider::None;
  }

  static Action adjust(Slider slider, int x, Settings& settings, Appearance& style) {
    const int width = right - left;
    const int distance = std::clamp(x - left, 0, width);
    const int percent = (distance * 100 + width / 2) / width;
    switch (slider) {
    case Slider::Volume:
      settings.volume = percent;
      return Action::Apply;
    case Slider::Brightness:
      settings.brightness = std::max(10, percent);
      return Action::Apply;
    case Slider::Motion:
      settings.motion = percent;
      return Action::Redraw;
    case Slider::Hue:
      style.hues[style.selected] = distance * 255 / width;
      return Action::Redraw;
    default:
      return Action::None;
    }
  }
};

class Controls {
public:
  bool down() const { return touch_.down; }
  Slider dragging() const { return slider_; }
  void cancel() {
    touch_.down = false;
    slider_ = Slider::None;
  }

  Action handle(Pointer point, Page page, Settings& settings, Appearance& style) {
    const auto [phase, x, y, now] = point;
    if (phase == Phase::Press) {
      touch_.press(x, y, now);
      previous_x_ = x;
      slider_ = touch_.down ? Tracks::at(page, x, y) : Slider::None;
      return Tracks::adjust(slider_, x, settings, style);
    }
    if (!touch_.down)
      return Action::None;
    if (phase == Phase::Lost) {
      cancel();
      return Action::Redraw;
    }
    if (phase == Phase::Move) {
      touch_.move(x, y);
      if (x == previous_x_)
        return Action::None;
      previous_x_ = x;
      return Tracks::adjust(slider_, x, settings, style);
    }
    const auto gesture = touch_.release(x, y, now);
    if (slider_ != Slider::None) {
      slider_ = Slider::None;
      return Action::Redraw;
    }
    if (gesture == Gesture::Left && page == Page::Face)
      return Action::Settings;
    if (gesture == Gesture::Right)
      return Action::Home;
    return gesture == Gesture::Tap ? tap(page, x, y, style) : Action::None;
  }

private:
  static Action tap(Page page, int x, int y, Appearance& style) {
    if (page == Page::Face)
      return Action::Talk;
    if (page == Page::Info && std::abs(x - 233) <= 145 && std::abs(y - 112) <= 22)
      return x <= 233 ? Action::Metrics : Action::Clock;
    if (x < 165 && y < (page == Page::Settings ? 96 : 99)) {
      if (page == Page::Metrics || page == Page::Clock)
        return Action::Info;
      return page == Page::Settings ? Action::Home : Action::Settings;
    }
    if (page == Page::Clock)
      return Action::Detail;
    if (page == Page::Style) {
      if (std::abs(x - 233) <= 122 && std::abs(y - 387) <= 24)
        return Action::Dial;
      for (int i = 0; i < 3; ++i)
        if (std::abs(x - Tracks::theme_x(i)) <= 51 && std::abs(y - 126) <= 26)
          style.theme = static_cast<Theme>(i);
      for (int i = 0; i < 5; ++i)
        if (std::abs(x - Tracks::swatch_x(i)) <= 27 && std::abs(y - 191) <= 28)
          style.selected = i;
      return Action::Redraw;
    }
    if (page == Page::Info) {
      if (std::abs(x - 233) <= 151 && std::abs(y - 178) <= 21)
        return Action::Provider;
      if (y >= 226 && y <= 280 && x >= 82 && x <= 384)
        return Action::Wake;
      if (y >= 330 && y <= 400 && x >= 140 && x <= 326)
        return Action::DeviceButton;
    }
    if (page == Page::Settings) {
      if (x >= 310 && x <= 384 && y >= 40 && y <= 90)
        return Action::Language;
      if (y >= 238 && y <= 298 && x >= 76 && x <= 390)
        return Action::Style;
      if (y >= 308 && y <= 372 && x >= 80 && x <= 386)
        return x < 233 ? Action::Mute : Action::Timeout;
      if (y >= 375 && y <= 434)
        return Action::Info;
    }
    return Action::None;
  }

  Touch touch_;
  Slider slider_ = Slider::None;
  int previous_x_ = 0;
};

} // namespace mimo
