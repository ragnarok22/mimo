#pragma once

#include "esphome/components/web_server_base/captive_dns.h"
#include "esphome/components/web_server_base/web_server_base.h"
#include "esphome/core/component.h"
#include "mimo/setup-wifi.h"
#include "profile.h"
#include <atomic>
#include <string>

namespace esphome::captive_portal {

// ESPHome WiFi owns AP lifetime and calls start/end. Only this profile replaces
// the stock portal, so no web OTA handler or GET credential endpoint is loaded.
class CaptivePortal final : public Component, public AsyncWebHandler {
public:
  CaptivePortal();
  void set_page(const char* page) { page_ = page; }
  void setup() override;
  void set_mode(Mode mode) { mode_ = mode; }
  void (*apply_profile)(const Profile&) = nullptr;
  bool restore_profile();
  float get_setup_priority() const override { return setup_priority::WIFI + 1.0f; }
  bool enable_wifi(bool paired, mimo::SetupWifi& setup);
  void start();
  void end();
  bool is_active() const { return active_.load(); }
  bool joining() const { return pending_.load(); }
  bool retry() const { return retry_.load(); }
  void connected();
  void loop() override { dns_.loop(); }
  bool canHandle(AsyncWebServerRequest*) const override { return is_active(); }
  void handleRequest(AsyncWebServerRequest* request) override;

private:
  void networks(AsyncWebServerRequest* request);
  void join(AsyncWebServerRequest* request);
  web_server_base::CaptiveDNS dns_;
  const char* page_{nullptr};
  std::atomic<bool> active_{false}, pending_{false}, retry_{false};
  Mode mode_ = Mode::Factory;
  Profile profile_{};
  std::string candidate_;
};

extern CaptivePortal* global_captive_portal;
} // namespace esphome::captive_portal
