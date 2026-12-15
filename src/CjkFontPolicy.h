#pragma once

#include <cstring>

namespace cjk_font_policy {

struct LanguageFont {
  const char* languageCode;
  const char* familyName;
};

inline constexpr LanguageFont LANGUAGE_FONTS[] = {
    {"ZH", "NotoSansSC"},
    {"JA", "NotoSansJP"},
};

inline const char* familyForLanguage(const char* languageCode) {
  if (!languageCode) return nullptr;
  for (const auto& font : LANGUAGE_FONTS) {
    if (std::strcmp(languageCode, font.languageCode) == 0) return font.familyName;
  }
  return nullptr;
}

inline bool isManagedFamily(const char* familyName) {
  if (!familyName) return false;
  for (const auto& font : LANGUAGE_FONTS) {
    if (std::strcmp(familyName, font.familyName) == 0) return true;
  }
  return false;
}

inline bool hasCompleteReaderSizes(bool size12, bool size14, bool size16, bool size18) {
  return size12 && size14 && size16 && size18;
}

inline bool canSelectReaderFamily(const char* currentFamily) {
  return !currentFamily || *currentFamily == '\0' || isManagedFamily(currentFamily);
}

}  // namespace cjk_font_policy
