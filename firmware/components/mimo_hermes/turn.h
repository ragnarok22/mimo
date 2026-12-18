#pragma once

#include "mimo/metrics.h"
#include "pcm.h"

namespace esphome::mimo_hermes {

// Single outstanding request. The worker publishes progress atomically and
// relinquishes the buffer only on Success or Failure, including after cancel.
enum class Stage { Started, Recognized, Answered, Success, Failure };

struct Job {
  uint8_t* data = nullptr;
  size_t size = 0; // zero on submission is a model probe
  std::atomic<bool> cancelled{false};
  char session[33]{};
  std::atomic<Stage> stage{Stage::Started};
};

// Main loop only. Mic callbacks and HTTP work never call into LVGL.
template <class Mic, class Speaker> class Turn {
public:
  Turn(Mic* mic, Speaker* speaker, unsigned threshold, unsigned silence)
      : capture(threshold, silence), mic_(mic), speaker_(speaker) {}

  void start() {
    pending_ = true;
    waiting_ = false;
  }

  void stop() {
    pending_ = false;
    if (phase_ == Recording)
      mic_->stop();
    if (phase_ == Playback)
      speaker_->stop();
    if (phase_ == Request || phase_ == Probe) {
      job.cancelled = true;
      return;
    }
    phase_ = Idle;
  }

  template <class App, class Submit> void tick(App& app, bool ready, uint32_t now, Submit submit) {
    using mimo::Mark;
    if (!ready) {
      if (online_) {
        online_ = false;
        app.connected(false);
      }
      stop();
      retry_ = false;
    }
    // Do not open the mic seconds after a tap if the previous owner stalls.
    if (pending_) {
      if (!waiting_) {
        waiting_ = true;
        tapped_ = now;
      } else if (now - tapped_ >= 1500) {
        pending_ = false;
        app.failed();
      }
    }
    if (phase_ == Request || phase_ == Probe) {
      const auto stage = job.stage.load();
      const bool done = stage == Stage::Success || stage == Stage::Failure;
      if (job.cancelled) {
        if (done)
          phase_ = Idle;
        return;
      }
      if (phase_ == Probe) {
        if (!done)
          return;
        phase_ = Idle;
        online_ = stage == Stage::Success;
        retry_ = !online_;
        since_ = now;
        if (online_)
          app.connected(true);
        return;
      }
      if (stage == Stage::Failure) {
        phase_ = Idle;
        app.failed();
        online_ = false;
        app.connected(false);
        retry_ = true;
        since_ = now;
        return;
      }
      if (stage >= Stage::Recognized && progress_ < Stage::Recognized) {
        app.mark(Mark::Recognized);
        app.mark(Mark::Intent);
      }
      if (stage >= Stage::Answered && progress_ < Stage::Answered) {
        app.mark(Mark::Answer);
        app.mark(Mark::Synthesis);
      }
      progress_ = stage;
      if (!done)
        return;
      app.mark(Mark::Synthesized);
      app.speaking();
      phase_ = Playback;
      cursor_ = 0;
      since_ = now;
    }
    if (!ready)
      return;
    if (phase_ == Idle) {
      if (!online_) {
        if (retry_ && now - since_ < 10000)
          return;
        phase_ = Probe;
        launch(0, submit);
      } else if (pending_ && mic_->is_stopped() && speaker_->is_stopped()) {
        pending_ = false;
        phase_ = Recording;
        capture.begin(job.data);
        since_ = now;
        mic_->start();
      }
      return;
    }
    if (phase_ == Recording) {
      const auto result = capture.result.load();
      if (result == Capture::Listening && now - since_ < 17000)
        return;
      mic_->stop();
      if (result != Capture::Speech) {
        phase_ = Idle;
        app.failed();
        return;
      }
      phase_ = Releasing;
      app.mark(Mark::SpeechEnd);
      app.thinking();
      since_ = now;
    }
    if (phase_ == Releasing && mic_->is_stopped()) {
      phase_ = Request;
      launch(capture.size, submit);
      return;
    }
    if (phase_ == Playback) {
      if (cursor_ < job.size) {
        const auto* data = job.data + cursor_;
        const auto n = speaker_->play(data, std::min<size_t>(2048, job.size - cursor_), 0);
        if (n) {
          if (!cursor_)
            app.mark(Mark::Audio);
          app.set_amplitude(amplitude(data, n));
          cursor_ += n;
          since_ = now;
          if (cursor_ == job.size)
            speaker_->finish();
        }
      } else if (speaker_->is_stopped()) {
        phase_ = Idle;
        app.finished();
        return;
      }
    }
    if (now - since_ >= 3000) {
      stop();
      app.failed();
    }
  }

  Job job;
  Capture capture;

private:
  template <class Submit> void launch(size_t size, Submit submit) {
    job.size = size;
    job.cancelled = false;
    job.stage = progress_ = Stage::Started;
    submit();
  }
  enum { Idle, Probe, Recording, Releasing, Request, Playback } phase_ = Idle;
  Mic* mic_;
  Speaker* speaker_;
  bool online_ = false, retry_ = false, pending_ = false, waiting_ = false;
  uint32_t since_ = 0, tapped_ = 0;
  size_t cursor_ = 0;
  Stage progress_ = Stage::Started;
};

} // namespace esphome::mimo_hermes
