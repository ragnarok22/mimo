#pragma once

#include <cstdint>

namespace mimo {

enum class Language : uint8_t { English, Spanish };

struct Locale {
  Language language = Language::English;

  const char* operator()(const char* english, const char* spanish) const {
    return language == Language::Spanish ? spanish : english;
  }

  void toggle() {
    language = language == Language::English ? Language::Spanish : Language::English;
  }

  const char* connection(bool online) const {
    return online ? (*this)("Connected", "Conectado") : (*this)("Disconnected", "Sin conexión");
  }
};
} // namespace mimo
