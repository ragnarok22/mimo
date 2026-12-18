#pragma once
#include <cstdint>

namespace mimo {

// These IDs cross the desktop socket and may be stored in preferences.
enum class ProviderId : uint8_t { Offline = 0, Assist = 1, Hermes = 2 };

struct VoiceProfile {
  ProviderId id = ProviderId::Offline;
  bool wake = false;

  const char* label() const {
    switch (id) {
    case ProviderId::Assist:
      return "Home Assistant Assist";
    case ProviderId::Hermes:
      return "Hermes";
    default:
      return nullptr;
    }
  }
};
} // namespace mimo
