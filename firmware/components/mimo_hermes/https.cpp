#include "protocol.h"
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <memory>
#include <string>
#include <strings.h>
#include <sys/select.h>

namespace esphome::mimo_hermes {
namespace {

struct Media {
  const char* expected;
  bool accepted = false;
  static esp_err_t header(esp_http_client_event_t* event) {
    if (event->event_id == HTTP_EVENT_ON_HEADER && !strcasecmp(event->header_key, "Content-Type")) {
      auto& media = *static_cast<Media*>(event->user_data);
      const size_t n = std::strcspn(event->header_value, ";");
      media.accepted =
          n == std::strlen(media.expected) && !strncasecmp(event->header_value, media.expected, n);
    }
    return ESP_OK;
  }
};

struct Https {
  const std::atomic<bool>& cancelled;
  size_t request(Endpoint endpoint, const char* path, const char* type, const Body& body,
                 const char* expected, uint8_t* out, size_t capacity,
                 PcmStream* stream = nullptr) const {
    auto deadline = esp_timer_get_time() + 60000000;
    const auto expired = [&] { return cancelled || esp_timer_get_time() >= deadline; };
    const auto url = std::string(endpoint.url) + path;
    Media media{expected};
    esp_http_client_config_t config{};
    config.url = url.c_str();
    config.method = type ? HTTP_METHOD_POST : HTTP_METHOD_GET;
    config.transport_type = HTTP_TRANSPORT_OVER_SSL;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.disable_auto_redirect = true;
    config.timeout_ms = 8000;
    config.buffer_size = 4096;
    config.buffer_size_tx = 2048;
    config.event_handler = Media::header;
    config.user_data = &media;
    auto client = esp_http_client_init(&config);
    if (!client)
      return 0;
    std::unique_ptr<esp_http_client, decltype(&esp_http_client_cleanup)> guard(
        client, esp_http_client_cleanup);
    const auto bearer = std::string("Bearer ") + endpoint.key;
    size_t length = 0;
    for (auto part : body)
      length += part.size();
    if (esp_http_client_set_header(client, "Authorization", bearer.c_str()) != ESP_OK ||
        (endpoint.session &&
         esp_http_client_set_header(client, "X-Hermes-Session-Id", endpoint.session) != ESP_OK) ||
        (type && esp_http_client_set_header(client, "Content-Type", type) != ESP_OK) || expired() ||
        esp_http_client_open(client, length) != ESP_OK)
      return 0;
    for (auto part : body) {
      while (!part.empty()) {
        if (expired())
          return 0;
        const auto n =
            esp_http_client_write(client, part.data(), std::min<size_t>(4096, part.size()));
        if (n <= 0)
          return 0;
        part.remove_prefix(n);
      }
    }

    // Poll for first response bytes so a slow agent doesn't hold up a cancelled
    // turn. Only this task accesses the TLS client or closes its socket.
    const int fd = esp_http_client_get_socket(client);
    if (fd < 0)
      return 0;
    while (!expired()) {
      fd_set read;
      FD_ZERO(&read);
      FD_SET(fd, &read);
      timeval wait{0, 200000};
      const auto result = select(fd + 1, &read, nullptr, nullptr, &wait);
      if (result < 0)
        return 0;
      if (result)
        break;
    }
    if (expired())
      return 0;
    const auto declared = esp_http_client_fetch_headers(client);
    if (declared < 0 || static_cast<size_t>(declared) > capacity ||
        esp_http_client_get_status_code(client) != 200 || !media.accepted)
      return 0;

    if (stream) {
      if (declared && (declared < 6 || declared % 2))
        return 0;
      // Backpressure intentionally paces long downloads to speaker speed.
      // Keep the original synthesis/header budget; allow 75 seconds to drain the body.
      deadline = esp_timer_get_time() + 75000000;
    }
    std::array<uint8_t, 4096> chunk;
    size_t size = 0;
    while (!expired()) {
      // A single read can include data cached during fetch_headers().
      const auto room = std::min<size_t>(4096, capacity - size);
      char extra;
      auto* destination = stream ? chunk.data() : out + size;
      const auto n = esp_http_client_read(
          client, room ? reinterpret_cast<char*>(destination) : &extra, room ? room : 1);
      if (n < 0 || n > static_cast<int>(room))
        return 0;
      if (!n)
        return esp_http_client_is_complete_data_received(client) &&
                       (!declared || static_cast<size_t>(declared) == size)
                   ? size
                   : 0;
      if (expired())
        return 0;
      if (stream && !stream->append({chunk.data(), static_cast<size_t>(n)}, [&] {
            if (expired())
              return false;
            vTaskDelay(1);
            return !expired();
          }))
        return 0;
      size += n;
    }
    return 0;
  }
};
} // namespace

bool exchange(const Protocol& protocol, Job& job) {
  Https http{job.cancelled};
  return protocol.run(job, http);
}

} // namespace esphome::mimo_hermes
