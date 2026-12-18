#include "../firmware/components/mimo_hermes/turn.h"
#include <cassert>
#include <vector>

using namespace esphome::mimo_hermes;

namespace {

void feed(Capture& capture, int frames, int16_t sample) {
  // The mic callback size need not match a 20 ms endpointing frame.
  std::array<int16_t, 160> block;
  block.fill(sample);
  for (int i = 0; i < 2 * frames; ++i)
    capture.append({reinterpret_cast<const uint8_t*>(block.data()), sizeof(block)}, true);
}

struct Mic {
  int started = 0;
  bool stopped = true, releasing = false;
  void start() {
    ++started;
    stopped = releasing = false;
  }
  void stop() { releasing = true; }
  bool is_stopped() const { return stopped; }
};

struct Output {
  bool stopped = true, draining = false;
  size_t bytes = 0, room = 16;
  bool is_stopped() const { return stopped; }
  size_t play(const uint8_t*, size_t length, int wait) {
    assert(!wait && !draining);
    stopped = false;
    const auto count = std::min(length, room);
    bytes += count;
    return count;
  }
  void finish() { draining = true; }
  void stop() { stopped = true; }
};

struct Device {
  Mic mic;
  Output out;
  Turn<Mic, Output> voice{&mic, &out, 400, 700};
  std::vector<uint8_t> data = std::vector<uint8_t>(capture_bytes);
  bool online = false;
  int errors = 0, completed = 0, turns = 0, checks = 0, speaking_count = 0;
  uint32_t now = 0;
  std::vector<mimo::Mark> marks;
  void connected(bool ready) { online = ready; }
  void mark(mimo::Mark stage) { marks.push_back(stage); }
  void failed() { ++errors; }
  void finished() { ++completed; }
  void speaking() { ++speaking_count; }
  void thinking() { assert(mic.releasing); }
  void set_amplitude(float level) { assert(level > 0 && level <= 1); }

  void tick(bool ready = true) {
    now += 20;
    voice.tick(*this, ready, now, [&] {
      assert(mic.is_stopped() && out.is_stopped());
      voice.job.size ? ++turns : ++checks;
    });
  }
  Device() {
    voice.job.data = data.data();
    tick(false);
    assert(checks == 0);
    tick();
    assert(checks == 1 && !online && !mic.started);
    voice.job.stage = Stage::Success;
    tick();
    assert(online && !mic.started);
  }
  void record() {
    voice.start();
    tick();
    feed(voice.capture, 6, -800);
    feed(voice.capture, 34, 0);
    tick();
    assert(!mic.releasing);
    feed(voice.capture, 1, 0);
    tick();
    assert(mic.releasing && turns == 0);
    mic.stopped = true;
    tick();
    assert(turns == 1 && voice.job.size == 41 * 640);
  }
  void respond() {
    const std::array<uint8_t, 48> pcm = [] {
      std::array<uint8_t, 48> bytes;
      bytes.fill(64);
      return bytes;
    }();
    assert(voice.job.stream.append(pcm, [] { return false; }));
    voice.job.stage = Stage::Success;
    tick();
  }
};

void rejection() {
  Device d;
  auto& capture = d.voice.capture;
  d.voice.start();
  d.tick();
  feed(capture, 5, 30000);
  feed(capture, 246, 0);
  d.tick();
  assert(d.errors == 1 && d.turns == 0);
  capture.begin(d.data.data());
  feed(capture, 760, -32768);
  assert(capture.result == Capture::Rejected && capture.size == capture_bytes);
  capture.begin(d.data.data());
  capture.append({d.data.data(), 1}, true);
  assert(capture.result == Capture::Rejected);
  capture.begin(d.data.data());
  capture.append({}, false);
  assert(capture.result == Capture::Rejected);
}

void conversion() {
  std::array<int16_t, 2400> data;
  data.fill(16000);
  auto* bytes = reinterpret_cast<uint8_t*>(data.data());
  assert(resample(bytes, sizeof(data) - 1) == 0);
  assert(resample(bytes, sizeof(data)) == 3200);
  for (int i = 12; i < 1600; ++i)
    assert(std::abs(data[i] - 16000) < 8);
  for (size_t i = 0; i < data.size(); ++i)
    data[i] = i % 2 ? -16000 : 16000;
  assert(resample(bytes, sizeof(data)) == 3200);
  assert(amplitude(bytes + 24, 3200 - 24) < 0.02f);
}
} // namespace

int main() {
  rejection();
  conversion();
  {
    Device d;
    d.record();
    d.voice.job.stage = Stage::Answered;
    std::vector<uint8_t> pcm(12288, 64);
    const auto start = d.now;
    assert(d.voice.job.stream.append({pcm.data(), 4097}, [] { return false; }));
    d.tick();
    assert(!d.out.bytes && !d.speaking_count);
    assert(d.voice.job.stream.append({pcm.data() + 4097, pcm.size() - 4097},
                                     [] { return false; }));
    d.tick();
    assert(d.now - start == 40 && d.out.bytes && d.speaking_count == 1);
    assert(d.voice.job.stage == Stage::Answered && !d.out.draining);
    d.voice.stop();
    const auto played = d.out.bytes;
    d.tick();
    assert(d.voice.job.cancelled && d.out.stopped && !d.completed);
    d.voice.job.stage = Stage::Failure;
    d.tick();
    assert(d.out.bytes == played && !d.errors);
  }
  {
    Device d;
    d.record();
    d.voice.job.stage = Stage::Answered;
    std::vector<uint8_t> pcm(12288, 64);
    assert(d.voice.job.stream.append(pcm, [] { return false; }));
    d.out.room = 2048;
    for (int i = 0; i < 5; ++i)
      d.tick();
    assert(d.out.bytes == 8192 && !d.out.draining && !d.completed);
    d.voice.job.stage = Stage::Success;
    d.tick();
    assert(d.out.draining && !d.completed);
    d.out.stopped = true;
    d.tick();
    assert(d.completed == 1);
  }
  {
    Device d;
    d.record();
    d.voice.job.stage = Stage::Answered;
    std::vector<uint8_t> pcm(12288, 64);
    assert(d.voice.job.stream.append(pcm, [] { return false; }));
    d.tick();
    d.voice.job.stage = Stage::Failure;
    d.tick();
    assert(d.out.stopped && !d.completed && d.errors == 1 && !d.online);
  }
  {
    Device d;
    d.record();
    d.voice.job.stage = Stage::Recognized;
    d.tick();
    d.voice.job.stage = Stage::Answered;
    d.tick();
    d.respond();
    assert(d.speaking_count == 1 && d.out.bytes == 16 && !d.out.draining);
    d.tick();
    assert(d.out.draining && !d.completed && d.out.bytes == 32);
    d.out.stopped = true;
    d.tick();
    assert(d.completed == 1 && !d.errors && d.marks.size() == 7);
    for (unsigned i = 0; i < d.marks.size(); ++i)
      assert(static_cast<unsigned>(d.marks[i]) == i);
  }
  {
    Device d;
    d.record();
    d.respond();
    d.voice.stop();
    d.tick();
    assert(d.out.stopped && !d.completed && d.out.bytes == 16);
  }
  {
    Device d;
    d.record();
    d.voice.stop();
    d.voice.start();
    d.tick();
    assert(d.voice.job.cancelled && d.mic.started == 1);
    d.respond();
    d.tick();
    assert(d.mic.started == 2 && !d.out.bytes && !d.completed);
    d.voice.stop();
    assert(d.mic.releasing);
  }
  {
    Device d;
    d.record();
    d.tick(false);
    assert(!d.online && d.voice.job.cancelled);
    d.respond();
    d.tick();
    assert(!d.out.bytes && d.checks == 2 && d.turns == 1);
  }
  {
    Device d;
    d.record();
    d.voice.job.stage = Stage::Failure;
    d.tick();
    assert(d.errors == 1 && !d.online);
    d.now += 10000;
    d.tick();
    assert(d.checks == 2 && d.turns == 1 && !d.voice.job.size);
    d.voice.job.stage = Stage::Success;
    d.tick();
    assert(d.online && d.mic.started == 1);
  }
  {
    Device d;
    d.record();
    d.out.room = 0;
    d.respond();
    d.now += 3000;
    d.tick();
    assert(d.out.stopped && d.errors == 1 && !d.completed);
    d.out.stopped = false;
    d.voice.start();
    d.tick();
    d.now += 1600;
    d.out.stopped = true;
    d.tick();
    assert(d.errors == 2 && d.mic.started == 1);
  }
}
