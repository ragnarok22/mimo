#include "captive_portal.h"
#include "esphome/components/wifi/scan_list.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/application.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"
#ifdef USE_API_NOISE
#include "esphome/components/api/api_server.h"
#include <mbedtls/base64.h>
#endif

namespace esphome::captive_portal {

CaptivePortal* global_captive_portal = nullptr;
CaptivePortal::CaptivePortal() {
  global_captive_portal = this;
}

void CaptivePortal::setup() {
  web_server_base::global_web_server_base->add_handler(this);
  disable_loop();
}

static auto storage(Mode mode) {
  return global_preferences->make_preference<Profile>(0x4D495101 + static_cast<uint32_t>(mode));
}

bool CaptivePortal::restore_profile() {
  if (!apply_profile)
    return true;
  if (!storage(mode_).load(&profile_))
    return false;
  apply_profile(profile_);
  return true;
}

bool CaptivePortal::enable_wifi(bool paired, mimo::SetupWifi& setup) {
  mimo::SetupWifi::Random bytes;
  if (!random_bytes(bytes.data(), bytes.size()))
    return false;
  setup.assign(App.get_friendly_name().c_str(), bytes);
  auto* radio = wifi::global_wifi_component;
  auto ap = radio->get_ap();
  ap.set_ssid(setup.network);
  ap.set_password(setup.passphrase);
  radio->set_ap(ap);
  // A router outage on an installed unit must not start the setup network.
  if (paired)
    radio->set_ap_timeout(0);
  radio->enable();
  return true;
}

void CaptivePortal::start() {
  if (active_.exchange(true))
    return;
  web_server_base::global_web_server_base->init();
  dns_.start(wifi::global_wifi_component->wifi_soft_ap_ip());
  enable_loop();
}

void CaptivePortal::end() {
  if (!active_.exchange(false))
    return;
  disable_loop();
  dns_.stop();
  web_server_base::global_web_server_base->deinit();
}

void CaptivePortal::connected() {
  auto* radio = wifi::global_wifi_component;
  // Suppress fallback on a later router outage, even in the first boot.
  radio->set_ap_timeout(0);
  const auto sta = radio->get_sta();
  char actual[wifi::SSID_BUFFER_SIZE];
  if (!candidate_.empty() && candidate_ == radio->wifi_ssid_to(actual) &&
      candidate_ == sta.get_ssid().str()) {
    if (apply_profile)
      storage(mode_).save(&profile_);
    radio->save_wifi_sta(sta.get_ssid().str(), sta.get_password().str());
  }
  candidate_.clear();
  pending_ = false;
  retry_ = false;
  cancel_timeout("join");
}

void CaptivePortal::networks(AsyncWebServerRequest* request) {
  auto* out = request->beginResponseStream("application/json");
  out->addHeader("Cache-Control", "no-store");
  out->printf(R"({"device":"%s","status":"%s","networks":[)", App.get_friendly_name().c_str(),
              joining() ? "joining"
              : retry() ? "retry"
                        : "idle");
  {
    wifi::ScanResultsLock lock(wifi::global_wifi_component);
    const auto& scans = wifi::global_wifi_component->get_scan_result();
    char escaped[32 * JSON_ESCAPE_MAX_EXPANSION + 1];
    unsigned count = 0;
    for (const auto& scan : scans) {
      bool secured = false;
      if (!wifi::should_show_scan_entry(scans, scan, secured) || scan.get_ssid().empty())
        continue;
      json_escape_into_buffer(escaped, scan.get_ssid());
      out->printf(R"(%s{"ssid":"%s","signal":%d,"locked":%s})", count ? "," : "", escaped,
                  scan.get_rssi(), secured ? "true" : "false");
      if (++count == 24)
        break;
    }
  }
  out->print("]}");
  request->send(out);
}

void CaptivePortal::join(AsyncWebServerRequest* request) {
  // Only the local page sends this header. The server also checks the browser origin.
  const auto header = request->get_header("X-Mimo-Setup");
  if (!header || *header != "1" || request->contentLength() == 0 ||
      request->contentLength() > (mode_ == Mode::Factory ? 384 : 4096)) {
    request->send(400);
    return;
  }
  const auto ssid = request->arg("ssid");
  const auto key = request->arg("password");
  if (ssid.empty() || ssid.size() > 32 || (!key.empty() && key.size() < 8) || key.size() > 63 ||
      ssid.find('\0') != std::string::npos || key.find('\0') != std::string::npos) {
    request->send(400);
    return;
  }
  auto fields = std::make_shared<Profile>();
  if (!fields->parse(mode_, *request)) {
    request->send(400);
    return;
  }
  std::array<uint8_t, 32> psk{};
#ifdef USE_API_NOISE
  if (mode_ == Mode::Assist || mode_ == Mode::Tailscale) {
    const auto encoded = request->arg("api_key");
    size_t written = 0;
    if (encoded.size() != 44 ||
        mbedtls_base64_decode(psk.data(), psk.size(), &written,
                              reinterpret_cast<const uint8_t*>(encoded.data()),
                              encoded.size()) != 0 ||
        written != psk.size() || noise::NoiseContext::is_all_zeros(psk)) {
      request->send(400);
      return;
    }
  }
#endif
  if (pending_.exchange(true)) {
    request->send(409);
    return;
  }
  retry_ = false;
  request->send(200, "text/plain", "Connecting");
  // Install the API key before starting the station. Persist Wi-Fi and the other
  // profile fields after a confirmed join. Keep all NVS writes on the main loop.
  defer([this, ssid, key, fields, psk] {
    if (!is_active() || wifi::global_wifi_component->is_connected()) {
      pending_ = false;
      return;
    }
#ifdef USE_API_NOISE
    if ((mode_ == Mode::Assist || mode_ == Mode::Tailscale) &&
        !api::global_api_server->save_noise_psk(psk)) {
      retry_ = true;
      pending_ = false;
      return;
    }
#endif
    if (apply_profile) {
      profile_ = *fields;
      apply_profile(profile_);
    }
    candidate_ = ssid;
    wifi::WiFiAP sta;
    sta.set_ssid(ssid);
    sta.set_password(key);
    auto* radio = wifi::global_wifi_component;
    radio->set_sta(sta);
    radio->start_connecting(sta);
    set_timeout("join", 25000, [this] {
      if (is_active()) {
        retry_ = true;
        pending_ = false;
      }
    });
  });
}

void CaptivePortal::handleRequest(AsyncWebServerRequest* request) {
  const auto host = request->get_header("Host");
  if (!host || (*host != "192.168.4.1" && *host != "192.168.4.1:80")) {
    if (request->method() == HTTP_GET)
      request->redirect("http://192.168.4.1/");
    else
      request->send(403);
    return;
  }
  httpd_req_t* raw = *request;
  if (request->method() == HTTP_POST && std::strcmp(raw->uri, "/join") == 0) {
    join(request);
  } else if (request->method() == HTTP_GET && std::strcmp(raw->uri, "/networks") == 0) {
    networks(request);
  } else if (request->method() == HTTP_GET && std::strcmp(raw->uri, "/") == 0) {
    auto* page =
        request->beginResponse(200, "text/html; charset=utf-8",
                               reinterpret_cast<const uint8_t*>(page_), std::strlen(page_));
    page->addHeader("Cache-Control", "no-store");
    page->addHeader("Content-Security-Policy",
                    "default-src 'self'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; "
                    "frame-ancestors 'none'; form-action 'self'; base-uri 'none'");
    request->send(page);
  } else if (request->method() == HTTP_GET) {
    request->redirect("http://192.168.4.1/");
  } else {
    request->send(404);
  }
}

} // namespace esphome::captive_portal
