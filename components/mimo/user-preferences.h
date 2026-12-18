#pragma once

#include "appearance.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"
#include "provider.h"
#include "schedule.h"
#include "settings.h"
#include "standby.h"

namespace mimo {

// Keys and record layouts are part of the on-device format. Older installs
// must be able to restore volume and mute even without the newer records.
class UserPreferences {
public:
  ProviderId preferred = ProviderId::Offline;
  Settings settings;
  Appearance style;
  Locale locale;
  Zone zone;
  Dial dial = Dial::Digital;
  bool wake_available = false, wake_enabled = false;

  void load() {
    zone_pref_ = record<Zone>(0x4D494D07);
    if (!zone_pref_.load(&zone) || !zone.valid())
      zone = {};
    provider_pref_ = record<ProviderId>(0x4D494D06);
    provider_pref_.load(&preferred);
    dial_pref_ = record<Dial>(0x4D494D05);
    if (!dial_pref_.load(&dial) || dial > Dial::Face)
      dial = Dial::Digital;
    settings_pref_ = record<Settings>(0x4D494D01);
    if (!settings_pref_.load(&settings) || !settings.valid())
      settings = {};
    saved_settings_ = settings;
    style_pref_ = record<Appearance>(0x4D494D04);
    if (!style_pref_.load(&style) || !style.valid())
      style = {};
    saved_style_ = style;
    language_pref_ = record<uint8_t>(0x4D494D03);
    uint8_t value = 0;
    locale.language =
        language_pref_.load(&value) && value == static_cast<uint8_t>(Language::Spanish)
            ? Language::Spanish
            : Language::English;
  }

  // Called before load() by the device and after load() by desktop voice.
  void configure_wake(bool available, bool persist) {
    wake_available = available;
    wake_enabled = false;
    persist_wake_ = available && persist;
    if (persist_wake_) {
      wake_pref_ = record<uint8_t>(0x4D494D02);
      uint8_t value = 0;
      wake_enabled = wake_pref_.load(&value) && value == 1;
    }
  }

  void set_wake(bool enabled) {
    wake_enabled = enabled;
    if (persist_wake_)
      write(wake_pref_, static_cast<uint8_t>(enabled), "wake preference");
  }

  void load_alarms(AlarmSettings& settings) {
    alarm_pref_ = record<AlarmSettings>(0x4D494D08);
    if (!alarm_pref_.load(&settings) || !settings.valid())
      settings = {};
    saved_alarms_ = settings;
  }

  void save_alarms(const AlarmSettings& settings) {
    if (settings.valid() && settings != saved_alarms_ && write(alarm_pref_, settings, "alarms"))
      saved_alarms_ = settings;
  }

  void set_zone(Zone value) {
    if (value.valid() && value != zone && write(zone_pref_, value, "time zone"))
      zone = value;
  }

  void prefer(ProviderId id) {
    if (preferred != id && write(provider_pref_, id, "voice provider"))
      preferred = id;
  }

  void toggle_language() {
    locale.toggle();
    write(language_pref_, static_cast<uint8_t>(locale.language), "display language");
  }

  void next_dial() {
    dial = static_cast<Dial>((static_cast<unsigned>(dial) + 1) % 3);
    write(dial_pref_, dial, "standby clock");
  }

  // Drags update the live values. Write changed records only on release or navigation.
  void commit() {
    if (style != saved_style_ && write(style_pref_, style, "appearance"))
      saved_style_ = style;
    if (settings != saved_settings_ && write(settings_pref_, settings, "settings"))
      saved_settings_ = settings;
  }

private:
  using Record = esphome::ESPPreferenceObject;
  template <typename T> static Record record(uint32_t id) {
    return esphome::global_preferences->make_preference<T>(id);
  }

  template <typename T> static bool write(Record& record, const T& value, const char* name) {
    if (record.save(&value) && esphome::global_preferences->sync())
      return true;
    ESP_LOGW("mimo", "Could not save %s", name);
    return false;
  }

  Record alarm_pref_;
  AlarmSettings saved_alarms_;
  Record zone_pref_, provider_pref_, settings_pref_, wake_pref_, language_pref_, style_pref_,
      dial_pref_;
  Settings saved_settings_;
  Appearance saved_style_;
  bool persist_wake_ = false;
};
} // namespace mimo
