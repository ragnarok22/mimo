#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <string>

namespace mimo {

struct SetupWifi {
  using Random = std::array<uint8_t, 20>;
  char network[20]{};
  std::string device, passphrase;

  void assign(const char* friendly_name, const Random& bytes) {
    constexpr const char* words[]{"Wink",  "Boop",  "Hush",   "Cloudy", "Pip",   "Mimsy",
                                  "Bloop", "Puff",  "Wiggle", "Peep",   "Blink", "Pogo",
                                  "Mochi", "Binky", "Twirl",  "Wisp"};
    device = friendly_name;
    const unsigned number = (bytes[1] * 256u + bytes[2]) % 100;
    std::snprintf(network, sizeof(network), "Mimo-%s%02u", words[bytes[0] % std::size(words)],
                  number);

    // Keep the password independent of the advertised SSID. The 16 symbols
    // after the word carry 80 random bits and avoid 0, 1, l and o for typing.
    constexpr char alphabet[] = "abcdefghijkmnpqrstuvwxyz23456789";
    static_assert(sizeof(alphabet) - 1 == 32);
    passphrase = words[bytes[3] % std::size(words)];
    passphrase.reserve(passphrase.size() + 20);
    for (size_t i = 4; i < bytes.size(); ++i) {
      if (i % 4 == 0)
        passphrase += '-';
      passphrase += alphabet[bytes[i] % 32];
    }
  }
};

} // namespace mimo
