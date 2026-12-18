#pragma once

#include "esphome/components/microphone/microphone.h"
#include "esphome/components/speaker/speaker.h"
#include "esphome/core/component.h"
#include "protocol.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace esphome::mimo_hermes {

class Hermes : public Component {
public:
  // The portal owns these strings for the lifetime of the image. Configure
  // before enabling Wi-Fi, while the worker is waiting for its first job.
  void use_profile(const char* chat, const char* chat_key, const char* audio, const char* audio_key,
                   const char* model) {
    protocol_ = {{chat, chat_key}, {audio, audio_key}, model};
  }

  Hermes(microphone::Microphone* mic, speaker::Speaker* speaker, const char* chat_url,
         const char* chat_key, const char* audio_url, const char* audio_key, const char* model,
         unsigned threshold, unsigned silence)
      : mic_(mic), turn_(mic, speaker, threshold, silence),
        protocol_{{chat_url, chat_key}, {audio_url, audio_key}, model} {}

  void setup() override;
  void forget() { fresh_ = true; }
  void start() { turn_.start(); }
  void stop() { turn_.stop(); }
  template <class App> void tick(App& app, bool ready, uint32_t now) {
    if (worker_)
      turn_.tick(app, ready, now, [this] {
        // No live worker owns this job until notification.
        if (turn_.job.size && fresh_) {
          turn_.job.session[0] = 0;
          fresh_ = false;
        }
        xTaskNotifyGive(worker_);
      });
  }

private:
  microphone::Microphone* mic_;
  Turn<microphone::Microphone, speaker::Speaker> turn_;
  Protocol protocol_;
  bool fresh_ = true;
  TaskHandle_t worker_ = nullptr;
  static void work(void* context);
};

} // namespace esphome::mimo_hermes
