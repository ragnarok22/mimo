// Uses the exact ArduinoJson headers installed by the firmware build.
#include "../../firmware/components/mimo_hermes/protocol.h"
#include <cassert>
#include <string>
#include <vector>

using namespace esphome::mimo_hermes;
using namespace std::literals;

namespace {
constexpr Protocol profile{
    {"https://chat.invalid/v1", "one"}, {"https://audio.invalid/v1", "two"}, "hermes-agent"};
constexpr auto complete =
    R"({"choices":[{"finish_reason":"stop","message":{"role":"assistant","content":" ¡Sí! "}}]})";

struct Fixture {
  std::vector<uint8_t> data = std::vector<uint8_t>(capture_bytes);
  Job job{data.data(), 640};
  std::string models = R"({"data":[{"id":"hermes-agent"}]})";
  std::string transcript = R"({"text":"  di \"hola\"  "})";
  std::string answer = complete;
  std::string audio = std::string(48000, 'a');
  int calls = 0, cancel = 0;

  bool run() {
    job.stream.reset(job.data);
    std::strcpy(job.session, "session");
    return profile.run(job, *this);
  }

  size_t request(Endpoint ep, std::string_view path, const char* type, const Body& body,
                 std::string_view accept, uint8_t* out, size_t capacity,
                 PcmStream* stream = nullptr) {
    if (path == "/chat/completions")
      assert(ep.session && ep.session == "session"sv);
    else
      assert(!ep.session);
    const bool chat = path == "/models" || path == "/chat/completions";
    assert(ep.url == (chat ? "https://chat.invalid/v1"sv : "https://audio.invalid/v1"sv));
    assert(ep.key == (chat ? "one"sv : "two"sv));
    assert(accept == (path == "/audio/speech" ? "audio/pcm" : "application/json"));
    if (++calls == cancel)
      job.cancelled = true;
    auto respond = [&](std::string_view value) -> size_t {
      if (value.size() > capacity)
        return 0;
      std::memcpy(out, value.data(), value.size());
      return value.size();
    };
    if (path == "/models") {
      assert(!type && body[0].empty());
      return respond(models);
    }
    if (path == "/audio/transcriptions") {
      assert(calls == 1 && std::string_view(type).starts_with("multipart/form-data; boundary="));
      assert(body[0].find("name=\"response_format\"\r\n\r\njson") != body[0].npos);
      assert(body[0].find("name=\"file\"; filename=\"mimo.wav\"") != body[0].npos);
      assert(body[1].size() == 44 && body[1].starts_with("RIFF") &&
             body[1].substr(8, 8) == "WAVEfmt ");
      assert(body[1].substr(24, 4) == "\x80\x3e\x00\x00"sv &&
             body[1].substr(40) == "\x80\x02\x00\x00"sv);
      assert(body[2].size() == 640 && body[3].ends_with("--\r\n"));
      return respond(transcript);
    }
    assert(std::string_view(type) == "application/json");
    JsonDocument json;
    assert(!deserializeJson(json, body[0]));
    if (path == "/chat/completions") {
      assert(calls == 2 && json["model"] == "hermes-agent" && json["stream"] == false);
      assert(json["messages"].size() == 1 && json["messages"][0]["role"] == "user");
      assert(json["messages"][0]["content"] == "di \"hola\"");
      return respond(answer);
    }
    assert(calls == 3 && path == "/audio/speech");
    assert(json["input"] == "¡Sí!" && json["response_format"] == "pcm");
    assert(stream && capacity == buffer_bytes);
    if (audio.size() > capacity)
      return 0;
    for (size_t i = 0; i < audio.size(); i += 4093) {
      const auto n = std::min<size_t>(4093, audio.size() - i);
      if (!stream->append({reinterpret_cast<const uint8_t*>(audio.data() + i), n},
                          [] { return false; }))
        return 0;
    }
    return audio.size();
  }
};
} // namespace

int main() {
  {
    Fixture f;
    f.job.size = 0;
    assert(f.run() && f.calls == 1);
    f.models = R"({"data":[{"id":"other"}]})";
    assert(!f.run());
  }
  {
    Fixture f;
    assert(f.run() && f.calls == 3 && f.job.stream.available() == 32000);
  }
  for (auto text : {"{}", R"({"text":" "})", R"({"text":34})", R"({"text":"bad\u0000text"})"}) {
    Fixture f;
    f.transcript = text;
    assert(!f.run() && f.calls == 1);
  }
  for (auto flag : {R"("failed":true)", R"("partial":true)", R"("completed":false)",
                    R"("error_code":"error")"}) {
    Fixture f;
    f.answer.insert(1, "\"hermes\":{"s + flag + "},");
    assert(!f.run() && f.calls == 2);
  }
  for (auto marker : {"stop", "assistant", "content"}) {
    Fixture f;
    f.answer.replace(f.answer.find(marker), std::strlen(marker), "other");
    assert(!f.run() && f.calls == 2);
  }
  for (int step : {1, 2, 3}) {
    Fixture f;
    f.cancel = step;
    assert(!f.run() && f.calls == step);
  }
  for (auto bytes : {""s, "short"s, "RIFF1234"s, std::string(buffer_bytes + 2, 'a')}) {
    Fixture f;
    f.audio = bytes;
    assert(!f.run());
  }
}
