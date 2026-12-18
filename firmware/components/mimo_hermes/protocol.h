#pragma once

#include "turn.h"
#include <ArduinoJson.h>
#include <array>
#include <string_view>

namespace esphome::mimo_hermes {

struct Endpoint {
  const char* url;
  const char* key;
  const char* session = nullptr;
};

constexpr size_t json_limit = 32 * 1024;
constexpr char json_type[] = "application/json";
constexpr char multipart[] = "multipart/form-data; boundary=mimo-voice-7cb8aa450f1a";
constexpr char prefix[] = "--mimo-voice-7cb8aa450f1a\r\n"
                          "Content-Disposition: form-data; name=\"response_format\"\r\n\r\njson\r\n"
                          "--mimo-voice-7cb8aa450f1a\r\n"
                          "Content-Disposition: form-data; name=\"file\"; filename=\"mimo.wav\"\r\n"
                          "Content-Type: audio/wav\r\n\r\n";
constexpr char suffix[] = "\r\n--mimo-voice-7cb8aa450f1a--\r\n";
using Body = std::array<std::string_view, 4>;

inline std::array<char, 44> wav_header(uint32_t bytes) {
  std::array<char, 44> header{};
  auto put = [&](int offset, uint32_t value) {
    for (int i = 0; i < 4; ++i)
      header[offset + i] = static_cast<char>(value >> (i * 8));
  };
  std::memcpy(header.data(), "RIFF", 4);
  put(4, 36 + bytes);
  std::memcpy(header.data() + 8, "WAVEfmt ", 8);
  put(16, 16);
  put(20, 0x00010001); // PCM, mono
  put(24, 16000);
  put(28, 32000);
  put(32, 0x00100002); // block alignment 2, 16 bits
  std::memcpy(header.data() + 36, "data", 4);
  put(40, bytes);
  return header;
}

inline std::string_view speech_text(JsonVariantConst field) {
  const auto text = field.as<JsonString>();
  if (!text || text.size() > 4096)
    return {};
  std::string_view value(text.c_str(), text.size());
  const auto start = value.find_first_not_of(" \t\r\n");
  if (start == value.npos || value.find('\0') != value.npos)
    return {};
  return value.substr(start, 1 + value.find_last_not_of(" \t\r\n") - start);
}

// A request consumes the entire body before writing its response into job.data.
// Only catalog probes are retried. Never replay a prompt that may have run tools.
struct Protocol {
  Endpoint chat, audio;
  const char* model;

  template <class Http> bool run(Job& job, Http& http) const {
    JsonDocument doc;
    auto receive = [&](Endpoint endpoint, const char* path, const char* type, const Body& body) {
      if (job.cancelled)
        return false;
      const auto n = http.request(endpoint, path, type, body, json_type, job.data, json_limit);
      return n && !job.cancelled && !deserializeJson(doc, job.data, n) && doc.is<JsonObject>() &&
             doc["error"].isNull();
    };
    if (!job.size) {
      if (!receive(chat, "/models", nullptr, {}))
        return false;
      for (auto item : doc["data"].as<JsonArrayConst>())
        if (item["id"] == model)
          return true;
      return false;
    }
    const auto header = wav_header(job.size);
    const Body upload{prefix, std::string_view(header.data(), header.size()),
                      std::string_view(reinterpret_cast<const char*>(job.data), job.size), suffix};
    if (!receive(audio, "/audio/transcriptions", multipart, upload))
      return false;
    const auto transcript = speech_text(doc["text"]);
    if (transcript.empty())
      return false;
    job.stage = Stage::Recognized;
    JsonDocument request;
    request["model"] = model;
    request["stream"] = false;
    auto message = request["messages"].to<JsonArray>().add<JsonObject>();
    message["role"] = "user";
    message["content"] = transcript;
    auto encode = [&]() -> Body {
      if (request.overflowed() || measureJson(request) > json_limit)
        return {};
      const auto length = serializeJson(request, job.data, json_limit);
      return {std::string_view(reinterpret_cast<const char*>(job.data), length)};
    };
    const auto prompt = encode();
    if (prompt[0].empty() ||
        !receive({chat.url, chat.key, job.session}, "/chat/completions", json_type, prompt))
      return false;
    const auto flags = doc["hermes"].as<JsonObjectConst>();
    const auto choice = doc["choices"][0].as<JsonObjectConst>();
    if (flags["failed"] == true || flags["partial"] == true || flags["completed"] == false ||
        (!flags["error_code"].isNull() && flags["error_code"] != "") ||
        choice["finish_reason"] != "stop" || choice["message"]["role"] != "assistant")
      return false;
    const auto reply = speech_text(choice["message"]["content"]);
    if (reply.empty())
      return false;
    job.stage = Stage::Answered;
    request.clear();
    request["input"] = reply;
    request["response_format"] = "pcm";
    const auto speech = encode();
    if (speech[0].empty() || job.cancelled)
      return false;
    const auto bytes = http.request(audio, "/audio/speech", json_type, speech, "audio/pcm",
                                    job.data, buffer_bytes);
    if (job.cancelled || bytes < 6 || std::memcmp(job.data, "RIFF", 4) == 0)
      return false;
    job.size = resample(job.data, bytes);
    return job.size != 0;
  }
};

} // namespace esphome::mimo_hermes
