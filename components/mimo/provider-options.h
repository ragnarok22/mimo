#pragma once

#include "provider.h"
#include <array>

namespace mimo {

// The platform advertises the profiles it can actually launch. Unknown bits
// and stale saved IDs never select an unsupported adapter.
struct ProviderOptions {
  uint8_t available = 0;
  uint8_t wake = 0;
  static constexpr std::array order{ProviderId::Assist, ProviderId::Hermes};

  static constexpr uint8_t bit(ProviderId id) {
    const auto index = static_cast<uint8_t>(id);
    return index < 8 ? 1U << index : 0;
  }

  constexpr bool contains(ProviderId id) const {
    for (auto item : order)
      if (item == id)
        return available & bit(id);
    return false;
  }

  constexpr VoiceProfile resolve(ProviderId preferred) const {
    for (auto id : order)
      if (contains(id) && (!contains(preferred) || id == preferred))
        return {id, bool(wake & bit(id))};
    return {};
  }

  constexpr ProviderId next(ProviderId current) const {
    bool found = false;
    for (auto item : order) {
      if (found && contains(item))
        return item;
      found |= current == item;
    }
    return resolve(ProviderId::Offline).id;
  }
};
} // namespace mimo
