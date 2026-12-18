#include "../factory/components/captive_portal/profile.h"
#include <cassert>
#include <map>
#include <string>

using namespace esphome::captive_portal;

struct Form {
  std::map<std::string, std::string> values;
  std::string arg(const char* key) const {
    const auto it = values.find(key);
    return it == values.end() ? "" : it->second;
  }
};

int main() {
  Profile p;
  Form f;
  assert(p.parse(Mode::Factory, f));
  assert(!p.parse(Mode::Hermes, f));
  assert(!p.parse(Mode::Tailscale, f));
  f.values["tailscale_key"] = "tskey-auth-test";
  assert(p.parse(Mode::Tailscale, f));
  f.values["chat_url"] = "https://chat.invalid/v1";
  f.values["audio_url"] = "https://audio.invalid:8443/voice/v1";
  f.values["model"] = "hermes-agent";
  f.values["chat_key"] = "test-chat";
  f.values["audio_key"] = "test-audio";
  assert(p.parse(Mode::Hermes, f));
  assert(std::string_view(p.model) == "hermes-agent");
  for (const auto* url :
       {"http://localhost/v1", "https://user@host/v1", "https://host/v1?key=x", "https://host:0/v1",
        "https://host:65536/v1", "https://host/../v1", "https:///v1", "https://host/v1#x",
        "https://host:abc/v1", "https://host/v1\r\nHost:foo"}) {
    f.values["audio_url"] = url;
    assert(!p.parse(Mode::Hermes, f));
  }
  f.values["audio_url"] = "https://audio.invalid/v1";
  for (const auto& token :
       {std::string(513, 'x'), std::string("x\r\nheader"), std::string("x\0y", 3)}) {
    f.values["chat_key"] = token;
    assert(!p.parse(Mode::Hermes, f));
  }
}
