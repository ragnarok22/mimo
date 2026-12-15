#pragma once

#include "assistant.h"

namespace mimo {

// ESPHome releases the physical microphone asynchronously. Queue a manual
// start behind that release when a tap interrupts a wake-word run.
class VoiceDriver {
public:
  template <class Provider> void submit(Command command, Provider& voice) {
    pending_ = command == Command::Stop ? Command::None : command;
    if (voice.is_running())
      voice.request_stop();
    issued_ = false;
  }

  template <class Provider> bool poll(Provider& voice) {
    if (voice.is_running())
      return false;
    if (pending_ != Command::None) {
      voice.set_use_wake_word(pending_ == Command::Watch);
      pending_ = Command::None;
      voice.request_start(false, true);
      issued_ = true;
      return false;
    }
    const bool finished = issued_;
    issued_ = false;
    return finished;
  }

private:
  Command pending_ = Command::None;
  bool issued_ = false;
};

inline VoiceDriver voice_driver;
} // namespace mimo
