#pragma once

#include "esphome/components/sdl/sdl_esphome.h"
#include "mimo/chime.h"

namespace mimo {

// The display's sound preference is independent of microphone mute.
// Open SDL output only for an audible reminder and release it on dismissal.
class DesktopChime {
public:
  void tick(bool enabled, uint8_t volume, uint32_t now) {
    if (!enabled) {
      if (device_)
        SDL_CloseAudioDevice(device_);
      device_ = 0;
      attempted_ = false;
      return;
    }
    if (attempted_ && now - last_ < Chime::repeat_ms)
      return;
    attempted_ = true;
    last_ = now;
    if (!device_) {
      SDL_AudioSpec spec{};
      spec.freq = 16000;
      spec.channels = 1;
      spec.format = AUDIO_S16SYS;
      spec.samples = 512;
      if (!SDL_WasInit(SDL_INIT_AUDIO) && SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
        return;
      device_ = SDL_OpenAudioDevice(nullptr, 0, &spec, nullptr, 0);
      if (!device_)
        return;
      SDL_PauseAudioDevice(device_, 0);
    }
    if (SDL_GetQueuedAudioSize(device_))
      return;
    std::array<int16_t, 400> block;
    for (unsigned pos = 0; pos < Chime::samples; pos += block.size()) {
      for (unsigned i = 0; i < block.size(); ++i)
        block[i] = Chime::sample(pos + i) * volume / 100;
      SDL_QueueAudio(device_, block.data(), sizeof(block));
    }
  }

private:
  SDL_AudioDeviceID device_ = 0;
  bool attempted_ = false;
  uint32_t last_ = 0;
};
} // namespace mimo
