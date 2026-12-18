#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>

namespace esphome::mimo_hermes {

// Capture and request bodies reuse PSRAM. Only a bounded PCM queue is needed for playback.
constexpr size_t buffer_bytes = 60 * 24000 * 2;
constexpr size_t capture_bytes = 15 * 16000 * 2;
constexpr size_t playback_bytes = 32 * 1024;
constexpr size_t prebuffer_bytes = 8 * 1024;
static_assert(playback_bytes <= capture_bytes);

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
class Resampler {
public:
  void convert(const uint8_t* input, uint8_t* output) {
    constexpr int16_t taps[]{234, -232, -1267, 2809, 9112, 6510, -110, -976, 211, 93, 0};
    std::memmove(history_.data(), history_.data() + 3, 16);
    std::memcpy(history_.data() + 8, input, 6);
    int32_t a = 0, b = 0;
    for (size_t j = 0; j < history_.size(); ++j) {
      a += taps[j] * history_[j];
      b += taps[j] * history_[10 - j];
    }
    for (auto value : {a, b}) {
      const int16_t sample = std::clamp<int32_t>(value / 16384, -32768, 32767);
      std::memcpy(output, &sample, 2);
      output += 2;
    }
  }

private:
  std::array<int16_t, 11> history_{};
};

inline size_t resample(uint8_t* pcm, size_t bytes) {
  if (bytes % 2 || bytes > buffer_bytes)
    return 0;
  Resampler converter;
  size_t written = 0;
  for (size_t i = 0; i + 6 <= bytes; i += 6) {
    converter.convert(pcm + i, pcm + written);
    written += 4;
  }
  return written;
}

// Single producer (HTTPS worker), single consumer (main loop). Published counters
// protect the bytes, and never wrap within the 60-second input limit.
class PcmStream {
public:
  // Reset only after the preceding worker and speaker have relinquished the queue.
  void reset(uint8_t* data) {
    data_ = data;
    read_ = write_ = 0;
    received_ = pending_ = 0;
    converter_ = {};
  }

  template <class Wait> bool append(std::span<const uint8_t> input, Wait wait) {
    if (input.size() > buffer_bytes - received_)
      return false;
    received_ += input.size();
    for (auto byte : input) {
      carry_[pending_++] = byte;
      if (pending_ != carry_.size())
        continue;
      const auto written = write_.load(std::memory_order_relaxed);
      if (!written && std::memcmp(carry_.data(), "RIFF", 4) == 0)
        return false;
      while (written - read_.load(std::memory_order_acquire) > playback_bytes - 4)
        if (!wait())
          return false;
      converter_.convert(carry_.data(), data_ + written % playback_bytes);
      write_.store(written + 4, std::memory_order_release);
      pending_ = 0;
    }
    return true;
  }

  // Preserve the old converter's handling of one or two trailing samples.
  bool finish() const { return received_ >= 6 && received_ % 2 == 0; }

  size_t available() const {
    return write_.load(std::memory_order_acquire) - read_.load(std::memory_order_relaxed);
  }

  std::span<const uint8_t> front() const {
    const auto offset = read_.load(std::memory_order_relaxed) % playback_bytes;
    return {data_ + offset, std::min(available(), playback_bytes - offset)};
  }

  void consume(size_t n) { read_.fetch_add(n, std::memory_order_release); }

private:
  uint8_t* data_ = nullptr;
  std::atomic<size_t> read_{0}, write_{0};
  Resampler converter_;
  std::array<uint8_t, 6> carry_{};
  size_t received_ = 0, pending_ = 0;
};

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
