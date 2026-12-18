#include "../firmware/components/mimo_hermes/pcm.h"
#include <cassert>
#include <vector>

using namespace esphome::mimo_hermes;

int main() {
  std::vector<uint8_t> storage(capture_bytes, 0xa5);
  PcmStream stream;
  stream.reset(storage.data());
  std::vector<uint8_t> input(buffer_bytes);
  for (size_t i = 0; i < input.size(); ++i)
    input[i] = static_cast<uint8_t>(i * 37 + 5);
  auto reference = input;
  reference.resize(resample(reference.data(), reference.size()));
  std::vector<uint8_t> output;
  size_t peak = 0, waits = 0;
  auto drain = [&] {
    peak = std::max(peak, stream.available());
    const auto data = stream.front();
    const auto n = std::min<size_t>(data.size(), 1024);
    output.insert(output.end(), data.begin(), data.begin() + n);
    stream.consume(n);
    return true;
  };
  for (size_t i = 0; i < input.size(); i += 4093) {
    const auto n = std::min<size_t>(4093, input.size() - i);
    assert(stream.append({input.data() + i, n}, [&] {
      ++waits;
      return drain();
    }));
    peak = std::max(peak, stream.available());
  }
  assert(stream.finish() && waits && peak == playback_bytes);
  while (stream.available())
    drain();
  assert(output == reference);
  assert(std::all_of(storage.begin() + playback_bytes, storage.end(),
                     [](uint8_t byte) { return byte == 0xa5; }));
  assert(!stream.append({input.data(), 2}, [] { return false; }));

  stream.reset(storage.data());
  assert(stream.append({input.data(), 49152}, [] { return false; }));
  assert(stream.available() == playback_bytes);
  int cancelled = 0;
  assert(!stream.append({input.data(), 6}, [&] {
    ++cancelled;
    return false;
  }));
  assert(cancelled == 1 && stream.available() == playback_bytes);

  stream.reset(storage.data());
  const uint8_t riff[]{'R', 'I', 'F', 'F', 0, 0};
  assert(stream.append({riff, 3}, [] { return false; }));
  assert(!stream.append({riff + 3, 3}, [] { return false; }));
  assert(!stream.available());
  stream.reset(storage.data());
  assert(stream.append({input.data(), 7}, [] { return false; }));
  assert(!stream.finish());
  stream.reset(storage.data());
  assert(stream.append({input.data(), 8}, [] { return false; }));
  assert(stream.finish() && stream.available() == 4);
}
