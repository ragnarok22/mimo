#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace mimo {

// The numeric values form the third byte of the desktop 'M' frame.
enum class Mark : uint8_t {
  SpeechEnd = 0,
  Recognized,
  Intent,
  Answer,
  Synthesis,
  Synthesized,
  Audio,
  Count
};

class Metrics {
public:
  using Duration = std::optional<uint32_t>;

  void start(uint32_t now) {
    marks_ = {};
    running_ = true;
    start_ = now;
    elapsed.reset();
  }
  void mark(Mark stage, uint32_t now) {
    if (!running_ || stage >= Mark::Count)
      return;
    auto& value = marks_[static_cast<unsigned>(stage)];
    if (!value)
      value = now - start_;
  }
  Duration between(Mark from, Mark to) const {
    if (from >= Mark::Count || to >= Mark::Count)
      return {};
    auto a = marks_[static_cast<unsigned>(from)], b = marks_[static_cast<unsigned>(to)];
    if (!a || !b || *b < *a)
      return {};
    return *b - *a;
  }
  void finish(uint32_t now) {
    if (!running_)
      return;
    running_ = false;
    elapsed = now - start_;
    ++completed;
  }
  void cancel() {
    if (running_)
      ++cancelled;
    running_ = false;
  }
  void fail() {
    running_ = false;
    ++errors;
  }
  void connection(bool online) {
    if (connected_ && !online)
      ++drops;
    if (online && !connected_ && seen_)
      ++reconnects;
    connected_ = online;
    seen_ |= online;
  }
  void rendered() { ++frames_; }
  bool sample(uint32_t now, bool face) {
    // Keep the most recent full second on the face when viewing diagnostics.
    if (!face) {
      showing_ = false;
      return false;
    }
    if (!showing_) {
      frames_ = 0;
      showing_ = true;
      window_ = now;
    }
    const auto delta = now - window_;
    if (delta < 1000)
      return false;
    fps = frames_ * 1000 / delta;
    frames_ = 0;
    window_ = now;
    return true;
  }

  Duration elapsed, fps, memory_kib;
  uint32_t completed = 0, cancelled = 0, errors = 0, drops = 0, reconnects = 0;

private:
  bool seen_ = false, connected_ = false, running_ = false, showing_ = false;
  uint32_t start_ = 0, window_ = 0, frames_ = 0;
  std::array<Duration, static_cast<unsigned>(Mark::Count)> marks_{};
};
} // namespace mimo
