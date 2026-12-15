#pragma once

#include <cstdio>
#include <cstring>
#include <iterator>

namespace mimo {

// App names end in the six hexadecimal digits added by ESPHome. Keep the
// nickname stable across reboots and leave the original mDNS identity alone.
class Identity {
public:
  void assign(const char* node) {
    const size_t n = std::strlen(node);
    const char* suffix = node + (n > 6 ? n - 6 : 0);
    unsigned hash = 0;
    for (auto* c = suffix; *c; ++c)
      hash = hash * 31 + static_cast<unsigned char>(*c);
    constexpr const char* names[]{"Wink",  "Boop",  "Hush",   "Cloudy", "Pip",  "Mimsy",
                                  "Bloop", "Puff",  "Wiggle", "Peep",   "Mimo", "Pogo",
                                  "Mochi", "Binky", "Twirl",  "Wisp"};
    name = names[hash % std::size(names)];
    std::snprintf(network, sizeof(network), "%s-%.6s", name, suffix);
    std::snprintf(device, sizeof(device), "Mimo %.6s", suffix);
  }

  const char* name = "Mimo";
  char network[24]{}, device[24]{};
};

enum class Step { Off, Waiting, Scan, Help, Joining, Retry, Link, Ready, Expired, Reset };

struct Onboarding {
  Step step = Step::Off;
  Identity identity;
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
