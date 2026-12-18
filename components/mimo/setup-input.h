#pragma once

#include "gesture.h"
#include "onboarding.h"
#include <algorithm>

namespace mimo {

class SetupInput {
public:
  void cancel() {
    touch_.down = false;
    holding_ = false;
  }
  bool holding() const { return holding_; }
  uint32_t progress(uint32_t now) const {
    return holding_ ? std::min(now - since_, duration) * 210 / duration : 0;
  }

  Action handle(Pointer point, Onboarding& setup, bool online, bool can_reset) {
    const auto [phase, x, y, now] = point;
    if (phase == Phase::Lost) {
      cancel();
      return Action::Redraw;
    }
    if (phase == Phase::Press) {
      touch_.press(x, y, now);
      holding_ = setup.step == Step::Reset && x >= 105 && x <= 361 && y >= 264 && y <= 322;
      since_ = now;
      return Action::None;
    }
    if (phase == Phase::Move) {
      touch_.move(x, y);
      if (holding_ && touch_.moved()) {
        holding_ = false;
        return Action::Redraw;
      }
      if (holding_ && now - since_ >= duration) {
        cancel();
        return Action::Erase;
      }
      return Action::None;
    }
    const bool redraw = holding_;
    holding_ = false;
    if (touch_.release(x, y, now) == Gesture::Tap)
      return tap(setup, x, y, online, can_reset);
    return redraw ? Action::Redraw : Action::None;
  }

private:
  static Action tap(Onboarding& setup, int x, int y, bool online, bool can_reset) {
    if (setup.scanning() && y >= 385) {
      if (x >= 264 && x <= 340)
        return Action::Language;
      if (x < 264) {
        setup.step = Step::Help;
        return Action::SetupChanged;
      }
    }
    if (setup.step == Step::Choose && x >= 78 && x <= 388) {
      for (unsigned i = 0; i < ProviderOptions::order.size(); ++i)
        if (std::abs(y - Onboarding::row(i)) <= 29 && setup.choose(ProviderOptions::order[i]))
          return Action::Pair;
    }
    if (setup.step == Step::Link && setup.profiles.available && x >= 110 && x <= 356 && y >= 325 &&
        y <= 398)
      return Action::ChooseAgain;
    if (x < 110 || x > 356 || y < 328 || y > 401)
      return Action::None;
    switch (setup.step) {
    case Step::Help:
      setup.step = Step::Scan;
      break;
    case Step::Ready:
      setup.step = Step::Off;
      break;
    case Step::Expired:
      return Action::Restart;
    case Step::Link:
      if (can_reset)
        setup.confirm_reset();
      break;
    case Step::Reset:
      setup.cancel_reset(online);
      break;
    default:
      return Action::None;
    }
    return Action::SetupChanged;
  }

  static constexpr uint32_t duration = 3000;
  Touch touch_;
  uint32_t since_ = 0;
  bool holding_ = false;
};

} // namespace mimo
