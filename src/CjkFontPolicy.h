#pragma once

#include <cstdint>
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

inline bool canSelectReaderFamily(const char* currentFamily, bool manuallySelected = false) {
  return !manuallySelected && (!currentFamily || *currentFamily == '\0' || isManagedFamily(currentFamily));
}

inline uint8_t suppressionBit(const char* familyName) {
  if (!familyName) return 0;
  if (std::strcmp(familyName, "NotoSansSC") == 0) return 1;
  if (std::strcmp(familyName, "NotoSansJP") == 0) return 2;
  return 0;
}

inline bool shouldDownloadAutomatically(const char* familyName, uint8_t suppressed, const char* currentFamily,
                                        bool manuallySelected) {
  const uint8_t bit = suppressionBit(familyName);
  return bit != 0 && !(suppressed & bit) && canSelectReaderFamily(currentFamily, manuallySelected);
}

}  // namespace cjk_font_policy
