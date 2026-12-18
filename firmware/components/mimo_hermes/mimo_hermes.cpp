#include "mimo_hermes.h"
#include "esphome/core/log.h"
#include <esp_heap_caps.h>
#include <esp_random.h>

namespace esphome::mimo_hermes {

bool exchange(const Protocol& protocol, Job& job);

void Hermes::setup() {
  auto& job = turn_.job;
  job.data =
      static_cast<uint8_t*>(heap_caps_malloc(capture_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!job.data || xTaskCreate(work, "mimo-https", 16384, this, 2, &worker_) != pdPASS) {
    heap_caps_free(job.data);
    job.data = nullptr;
    worker_ = nullptr;
    ESP_LOGE("mimo.hermes", "Insufficient memory for voice");
    mark_failed();
    return;
  }
  mic_->add_data_callback([this](const microphone::AudioCapture& audio) {
    const auto& info = audio.stream_info;
    turn_.capture.append(audio.data, info.get_bits_per_sample() == 16 && info.get_channels() == 1 &&
                                         info.get_sample_rate() == 16000);
  });
}

void Hermes::work(void* context) {
  auto& self = *static_cast<Hermes*>(context);
  auto& job = self.turn_.job;
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (job.size && !job.session[0]) {
      uint8_t bytes[16];
      esp_fill_random(bytes, sizeof(bytes));
      constexpr char digits[] = "0123456789abcdef";
      for (size_t i = 0; i < sizeof(bytes); ++i) {
        job.session[2 * i] = digits[bytes[i] >> 4];
        job.session[2 * i + 1] = digits[bytes[i] & 15];
      }
    }
    const bool success = exchange(self.protocol_, job);
    if (!success && !job.cancelled)
      ESP_LOGW("mimo.hermes", "%s request failed",
               !job.size                        ? "Model"
               : job.stage == Stage::Recognized ? "Chat"
               : job.stage == Stage::Answered   ? "Speech"
                                                : "Transcription");
    job.stage = success ? Stage::Success : Stage::Failure;
  }
}

} // namespace esphome::mimo_hermes
