#pragma once

#include <algorithm>
#include <cstring>
#include <string_view>

namespace esphome::captive_portal {

enum class Mode { Factory, Assist, Tailscale, Hermes };

// A fixed, versioned preference per profile. The API key lives in ESPHome's
// native keystore. A web response never serializes this record.
struct Profile {
  char chat_url[257]{}, audio_url[257]{}, model[129]{};
  char chat_key[513]{}, audio_key[513]{}, tailscale_key[257]{};

  template <size_t N> static bool field(char (&dest)[N], std::string_view value) {
    if (value.empty() || value.size() >= N ||
        !std::all_of(value.begin(), value.end(),
                     [](unsigned char c) { return c >= 33 && c <= 126; }))
      return false;
    std::memcpy(dest, value.data(), value.size());
    dest[value.size()] = 0;
    return true;
  }

  static bool endpoint(std::string_view url) {
    if (!url.starts_with("https://") || !url.ends_with("/v1"))
      return false;
    url.remove_prefix(8);
    const auto slash = url.find('/');
    const auto host = url.substr(0, slash);
    const auto colon = host.find(':');
    const auto name = host.substr(0, colon);
    constexpr auto letters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";
    if (name.empty() || name.front() == '.' || name.back() == '.' || name.find("..") != name.npos)
      return false;
    for (char c : name)
      if (c != '.' && std::strchr(letters, c) == nullptr)
        return false;
    if (colon != host.npos) {
      const auto port = host.substr(colon + 1);
      if (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != port.npos)
        return false;
      unsigned number = 0;
      for (char c : port)
        number = number * 10 + c - '0';
      if (!number || number > 65535)
        return false;
    }
    const auto path = url.substr(slash);
    if (path.find("//") != path.npos)
      return false;
    for (char c : path)
      if (c != '/' && c != '_' && std::strchr(letters, c) == nullptr)
        return false;
    return true;
  }

  template <class Request> bool parse(Mode mode, Request& req) {
    if (mode == Mode::Tailscale)
      return field(tailscale_key, req.arg("tailscale_key")) &&
             std::string_view(tailscale_key).starts_with("tskey-auth-");
    if (mode != Mode::Hermes)
      return true;
    return field(chat_url, req.arg("chat_url")) && endpoint(chat_url) &&
           field(audio_url, req.arg("audio_url")) && endpoint(audio_url) &&
           field(model, req.arg("model")) && field(chat_key, req.arg("chat_key")) &&
           field(audio_key, req.arg("audio_key"));
  }
};

} // namespace esphome::captive_portal
