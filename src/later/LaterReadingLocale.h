#pragma once

#include <ArduinoJson.h>
#include <I18n.h>

#include <string>
#include <string_view>

namespace later {
inline const char* articleLocale() {
  if (I18N.getLanguage() == Language::JA) return "ja";
  return I18N.getLanguage() == Language::ZH ? "zh-Hans" : "en";
}

inline std::string_view localized(JsonVariantConst map, std::string_view code) {
  const char* value = map[code] | "";
  if (*value) return value;
  return map["en"] | "";
}

inline std::string_view titlePrefix(std::string_view text, size_t limit = 512) {
  if (text.size() <= limit) return text;
  while (limit && (text[limit] & 0xc0) == 0x80) --limit;
  return text.substr(0, limit);
}

inline std::string articleTitle(JsonVariantConst title, std::string_view code) {
  std::string_view text = title | "";
  if (text.empty() && code != "ja") text = localized(title["translations"], code);
  if (text.empty()) {
    std::string original;
    for (JsonVariantConst part : title["segments"].as<JsonArrayConst>()) {
      std::string_view segment = part["text"] | "";
      const auto prefix = titlePrefix(segment, 512 - original.size());
      original += prefix;
      if (prefix.size() < segment.size() || original.size() == 512) break;
    }
    if (!original.empty()) return original;
    text = localized(title["translations"], "ja");
  }
  return std::string(titlePrefix(text));
}
}  // namespace later
