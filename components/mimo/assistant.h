#pragma once

#include <cstdint>

namespace mimo {

enum class State {
  Booting,
  Idle,
  Listening,
  Thinking,
  Speaking,
  Sleeping,
  Muted,
  Disconnected,
  Error
};
enum class Command { None, Start, Stop };

class Assistant {
public:
  State state() const { return state_; }
  bool online() const { return online_; }
  bool active() const {
    return state_ == State::Listening || state_ == State::Thinking || state_ == State::Speaking;
  }

  void begin(uint32_t now, bool muted) {
    muted_ = muted;
    enter(State::Booting, now);
  }

  void tick(uint32_t now, uint32_t sleep_ms) {
    if ((state_ == State::Booting && now - since_ >= 1400) ||
        (state_ == State::Error && now - since_ >= 4000)) {
      rest(now);
    }
    if (sleep_ms && !active() && state_ == resting_state() && now - since_ >= sleep_ms)
      enter(State::Sleeping, now);
  }

  Command connect(bool online, uint32_t now) {
    online_ = online;
    if (state_ == State::Sleeping || state_ == State::Booting || (online && active()))
      return Command::None;
    return rest(now);
  }

  Command mute(bool muted, uint32_t now) {
    muted_ = muted;
    return rest(now);
  }

  Command tap(uint32_t now) {
    if (active() || state_ == State::Sleeping || state_ == State::Error)
      return rest(now);
    if (state_ != State::Idle || muted_ || !online_)
      return Command::None;
    enter(State::Listening, now);
    return Command::Start;
  }

  // Ignore callbacks that arrive after a cancellation or a disconnect.
  void progress(State next, uint32_t now) {
    if (!active())
      return;
    if (next == State::Idle)
      rest(now);
    else if (next == State::Listening || next == State::Speaking || next == State::Error ||
             (next == State::Thinking && state_ == State::Listening))
      enter(next, now);
  }

  void preview(State state, uint32_t now) {
    online_ = state != State::Disconnected;
    enter(state, now);
  }

  void activity(uint32_t now) {
    if (state_ == State::Sleeping || state_ == resting_state())
      rest(now);
  }

private:
  State resting_state() const {
    if (muted_)
      return State::Muted;
    return online_ ? State::Idle : State::Disconnected;
  }

  Command rest(uint32_t now) {
    const auto command = active() ? Command::Stop : Command::None;
    enter(resting_state(), now);
    return command;
  }

  void enter(State state, uint32_t now) {
    state_ = state;
    since_ = now;
  }

  State state_ = State::Booting;
  uint32_t since_ = 0;
  bool online_ = false;
  bool muted_ = false;
};

} // namespace mimo
