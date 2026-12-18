#pragma once

#include "mimo/app.h"
#include <cerrno>
#include <cstdlib>
#include <string_view>
#include <sys/socket.h>
#include <unistd.h>

namespace mimo {

// Only a desktop voice launcher supplies this private socket. Each frame has three bytes:
// operation, turn number, value. The UI never receives credentials or raw audio.
class VoiceBridge {
public:
  bool attach(void (*select_provider)(ProviderId)) {
    const char* value = std::getenv("MIMO_VOICE_FD");
    if (!value)
      return false;
    fd_ = std::atoi(value);
#ifdef SO_NOSIGPIPE
    int yes = 1;
    setsockopt(fd_, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof(yes));
#endif
    auto mask = [](const char* name) -> uint8_t {
      const auto* value = std::getenv(name);
      return value ? std::atoi(value) : 0;
    };
    app.on_select = select_provider;
    ProviderOptions options{mask("MIMO_VOICE_OPTIONS"), mask("MIMO_VOICE_WAKE")};
    if (std::getenv("MIMO_ONBOARD")) {
      // Desktop networking already exists. Leave every profile disconnected until chosen.
      app.setup_start(nullptr, options);
      app.setup_link("");
    } else {
      app.offer_providers(options);
    }
    return true;
  }

  void select(ProviderId id) {
    switching_ = true;
    ++turn_;
    send_frame('P', static_cast<uint8_t>(id));
  }

  void command(Command cmd) {
    if (cmd == Command::Stop) {
      send_frame('X', 0);
      ++turn_; // Drop any events queued before cancellation.
      return;
    }
    ++turn_;
    send_frame(cmd == Command::Watch ? 'W' : 'S', app.settings().volume);
  }

  void forget() { send_frame('F', 0); }

  void volume(uint8_t value) { send_frame('V', value); }

  void poll() {
    // Bound the work per LVGL tick and tolerate partial stream reads.
    for (int i = 0; fd_ >= 0 && i < 32; ++i) {
      const auto n = ::recv(fd_, frame_ + used_, sizeof(frame_) - used_, MSG_DONTWAIT);
      if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
        return;
      if (n <= 0) {
        disconnect();
        return;
      }
      used_ += n;
      if (used_ == sizeof(frame_)) {
        used_ = 0;
        receive(frame_[0], frame_[1], frame_[2]);
      }
    }
  }

private:
  void disconnect() {
    ::close(fd_);
    fd_ = -1;
    app.connected(false);
    ESP_LOGE("mimo", "Voice helper stopped. Restart the selected desktop voice target.");
  }

  void send_frame(uint8_t op, uint8_t value) {
    if (fd_ < 0)
      return;
    const uint8_t bytes[]{op, turn_, value};
    int flags = MSG_DONTWAIT;
#ifdef MSG_NOSIGNAL
    flags |= MSG_NOSIGNAL;
#endif
    // Fail closed if the helper is no longer consuming commands, especially Stop.
    if (::send(fd_, bytes, sizeof(bytes), flags) != sizeof(bytes))
      disconnect();
  }

  void receive(uint8_t op, uint8_t turn, uint8_t value) {
    if (switching_) {
      if (op == 'P' && turn == turn_ && value == static_cast<uint8_t>(app.provider().id))
        switching_ = false;
      return;
    }
    if (op == '+' || op == '-') {
      app.connected(op == '+');
      return;
    }
    if (turn != turn_)
      return;
    switch (op) {
    case 'L':
      app.listening();
      break;
    case 'T':
      app.thinking();
      break;
    case 'M':
      app.mark(static_cast<Mark>(value));
      break;
    case 'A':
      app.mark(Mark::Audio);
      if (!app.is_speaking())
        app.speaking();
      app.set_amplitude(value / 255.0f);
      break;
    case 'D':
      app.finished();
      break;
    case 'E':
      app.failed();
      break;
    }
  }

  bool switching_ = false;
  int fd_ = -1;
  uint8_t turn_ = 0;
  uint8_t frame_[3]{};
  size_t used_ = 0;
};

inline VoiceBridge voice_bridge;

} // namespace mimo
