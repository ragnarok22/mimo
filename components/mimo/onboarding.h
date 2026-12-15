#pragma once

#include "setup-wifi.h"
#include <cstdio>

namespace mimo {

enum class Step { Off, Waiting, Scan, Help, Joining, Retry, Link, Ready, Expired, Reset };

struct Onboarding {
  Step step = Step::Off;
  SetupWifi wifi;
  char address[64]{};
  bool scanning() const { return step == Step::Scan || step == Step::Retry; }
  bool active() const { return step != Step::Off; }

  void confirm_reset() {
    reset_from_ = step;
    step = Step::Reset;
  }

  void cancel_reset(bool online) {
    step = reset_from_;
    assist(online);
  }

  bool expire() {
    if (!active() || step == Step::Ready || step == Step::Expired)
      return false;
    step = Step::Expired;
    return true;
  }

  bool status(bool portal, bool joining, bool retry) {
    if (!active() || step == Step::Expired || step == Step::Ready || step == Step::Reset)
      return false;
    const auto before = step;
    if (joining) {
      step = Step::Joining;
    } else if (portal) {
      if (step != Step::Help)
        step = retry ? Step::Retry : Step::Scan;
    } else if (step != Step::Link) {
      step = Step::Waiting;
    }
    return step != before;
  }

  bool link(const char* ip, bool connected = false) {
    if (!active() || step == Step::Expired || step == Step::Reset || step == Step::Ready)
      return false;
    std::snprintf(address, sizeof(address), "%.63s", ip);
    step = Step::Link;
    assist(connected);
    return true;
  }

  bool assist(bool connected) {
    const auto before = step;
    if (connected && step == Step::Link)
      step = Step::Ready;
    else if (!connected && step == Step::Ready)
      step = Step::Link;
    return step != before;
  }

private:
  Step reset_from_ = Step::Off;
};
} // namespace mimo
