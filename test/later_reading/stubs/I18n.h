#pragma once
#include <cstdint>

enum class Language { EN, JA, ZH };
inline struct TestLanguage {
  Language value = Language::JA;
  Language getLanguage() const { return value; }
} I18N;
