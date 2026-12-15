#pragma once

#include "setup-wifi.h"
#include <cstdio>

namespace mimo {

enum class Step { Off, Waiting, Scan, Help, Joining, Retry, Link, Ready, Expired, Reset };

struct Onboarding {
  Step step = Step::Off;
  SetupWifi wifi;
  char address[64]{};
  bool active() const { return step != Step::Off; }

  void status(bool portal, bool joining, bool retry) {
    if (!active() || step == Step::Expired || step == Step::Ready || step == Step::Reset)
      return;
    if (joining) {
      step = Step::Joining;
    } else if (portal) {
      if (step != Step::Help)
        step = retry ? Step::Retry : Step::Scan;
    } else if (step != Step::Link) {
      step = Step::Waiting;
    }
  }

  void link(const char* ip) {
    if (active() && step != Step::Expired && step != Step::Reset && step != Step::Ready) {
      std::snprintf(address, sizeof(address), "%.63s", ip);
      step = Step::Link;
    }
  }

  void assist(bool connected) {
    if (connected && step == Step::Link)
      step = Step::Ready;
    else if (!connected && step == Step::Ready)
      step = Step::Link;
  }
};
} // namespace mimo
