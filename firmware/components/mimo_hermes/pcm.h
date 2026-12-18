#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>

namespace esphome::mimo_hermes {

// The mic, HTTPS worker and speaker own the same PSRAM region in sequence.
constexpr size_t buffer_bytes = 60 * 24000 * 2;
constexpr size_t capture_bytes = 15 * 16000 * 2;

class Capture {
public:
  enum Result { Listening, Speech, Rejected };
  Capture(unsigned threshold, unsigned silence_ms)
      : minimum_(uint64_t(threshold) * threshold * 320), quiet_frames_((silence_ms + 19) / 20) {}

  // Called only with the microphone stopped.
  void begin(uint8_t* data) {
    data_ = data;
    size = samples_ = voiced_ = quiet_ = 0;
    energy_ = 0;
    result = Listening;
  }

  // The audio task owns the counters until it publishes a terminal result.
  void append(std::span<const uint8_t> chunk, bool valid) {
    if (result != Listening)
      return;
    if (!valid || chunk.size() % 2) {
      result = Rejected;
      return;
    }
    const size_t n = std::min(chunk.size(), capture_bytes - size);
    std::memcpy(data_ + size, chunk.data(), n);
    for (size_t i = 0; i < n; i += 2) {
      int16_t sample;
      std::memcpy(&sample, chunk.data() + i, 2);
      size += 2;
      energy_ += int32_t(sample) * sample;
      if (++samples_ != 320)
        continue;
      if (energy_ >= minimum_) {
        ++voiced_;
        quiet_ = 0;
      } else if (voiced_ < 6) {
        voiced_ = 0;
      } else if (++quiet_ >= quiet_frames_) {
        result = Speech;
        return;
      }
      energy_ = samples_ = 0;
    }
    // Never submit a clipped command or a room full of silence.
    if (size == capture_bytes || (!voiced_ && size >= 5 * 32000))
      result = Rejected;
  }

  std::atomic<Result> result{Rejected};
  size_t size = 0;

private:
  const uint64_t minimum_;
  const unsigned quiet_frames_;
  uint8_t* data_ = nullptr;
  uint64_t energy_ = 0;
  unsigned samples_ = 0, voiced_ = 0, quiet_ = 0;
};

// 24 kHz s16le mono to the ES8311's 16 kHz. Two mirrored phases of a
// windowed sinc (6.96 kHz cutoff, Q14). Read three samples before writing two.
inline size_t resample(uint8_t* pcm, size_t bytes) {
  if (bytes % 2 || bytes > buffer_bytes)
    return 0;
  constexpr int16_t taps[]{234, -232, -1267, 2809, 9112, 6510, -110, -976, 211, 93, 0};
  std::array<int16_t, 11> history{};
  size_t written = 0;
  for (size_t i = 0; i + 6 <= bytes; i += 6) {
    std::memmove(history.data(), history.data() + 3, 16);
    std::memcpy(history.data() + 8, pcm + i, 6);
    int32_t a = 0, b = 0;
    for (size_t j = 0; j < history.size(); ++j) {
      a += taps[j] * history[j];
      b += taps[j] * history[10 - j];
    }
    for (auto value : {a, b}) {
      const int16_t sample = std::clamp<int32_t>(value / 16384, -32768, 32767);
      std::memcpy(pcm + written, &sample, 2);
      written += 2;
    }
  }
  return written;
}

inline float amplitude(const uint8_t* data, size_t size) {
  int peak = 0;
  for (size_t i = 0; i + 1 < size; i += 2) {
    int16_t sample;
    std::memcpy(&sample, data + i, 2);
    peak = std::max(peak, std::abs(int(sample)));
  }
  return std::min(1.f, peak / 16000.f);
}

} // namespace esphome::mimo_hermes
