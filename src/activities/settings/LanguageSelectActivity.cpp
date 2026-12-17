#include "LanguageSelectActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Memory.h>
#include <WiFi.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <utility>

#include "CjkFontPolicy.h"
#include "CrossPointSettings.h"
#include "I18nKeys.h"
#include "MappedInputManager.h"
#include "SdCardFontSystem.h"
#include "activities/settings/FontDownloadActivity.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

// These names must work before any CJK UI font is installed or selected.
static const char* languageSelectionLabel(const Language language) {
  switch (language) {
    case Language::JA:
      return "Japanese (Nihongo)";
    case Language::ZH:
      return "Chinese (Jianti Zhongwen)";
    default:
      return "English";
  }
}

LanguageSelectActivity::LanguageSelectActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("LanguageSelect", renderer, mappedInput) {}

void LanguageSelectActivity::onEnter() {
  UiListActivity::onEnter();

  // Open on the current language, which may sit past the first page; the first
  // screen build pulls the viewport to it (ListNav follow-on-build).
  const auto currentLang = static_cast<uint8_t>(I18N.getLanguage());
  const auto* begin = std::begin(SORTED_LANGUAGE_INDICES);
  const auto* end = std::end(SORTED_LANGUAGE_INDICES);
  const auto* it = std::find(begin, end, currentLang);
  nav.selected = (it != end) ? static_cast<int>(std::distance(begin, it)) : 0;

  // Built once here rather than every buildScreen() call: labels are static,
  // and the "Selected" marker can't go stale mid-visit since activateIndex()
  // finishes the activity immediately on selection.
  for (int i = 0; i < totalItems; ++i) {
    fui::ListItem item;
    item.label = languageSelectionLabel(static_cast<Language>(SORTED_LANGUAGE_INDICES[i]));
    if (SORTED_LANGUAGE_INDICES[i] == currentLang) {
      item.value = tr(STR_SELECTED);
    }
    item.actionValue = static_cast<int16_t>(i);
    rowItems[i] = item;
  }
}

const char* LanguageSelectActivity::headerTitle() const { return tr(STR_LANGUAGE); }

void LanguageSelectActivity::activateIndex(const int index) {
  // The activated row leaves this screen; a lingering flash would gray an
  // unrelated element on the next render.
  app.clearTapFlash();
  nav.selected = index;
  const uint8_t langIndex = SORTED_LANGUAGE_INDICES[index];

  {
    RenderLock lock(*this);
    I18N.setLanguage(static_cast<Language>(langIndex));
    sdFontSystem.applyUiFont(renderer, SETTINGS.uiFontFamilyName);
  }

  SETTINGS.language = langIndex;
  SETTINGS.saveToFile();

  const char* family = cjk_font_policy::familyForLanguage(LANGUAGE_CODES[langIndex]);
  const auto* installed = family ? sdFontSystem.registry().findFamily(family) : nullptr;
  const bool fullReaderFontReady =
      cjk_font_policy::hasCompleteReaderSizes(installed && installed->hasSize(12), installed && installed->hasSize(14),
                                              installed && installed->hasSize(16), installed && installed->hasSize(18));
  if (family && fullReaderFontReady &&
      cjk_font_policy::canSelectReaderFamily(SETTINGS.sdFontFamilyName, SETTINGS.readerFontExplicit)) {
    if (std::strcmp(SETTINGS.sdFontFamilyName, family) != 0) {
      snprintf(SETTINGS.sdFontFamilyName, sizeof(SETTINGS.sdFontFamilyName), "%s", family);
      SETTINGS.saveToFile();
    }
    RenderLock lock(*this);
    sdFontSystem.ensureLoaded(renderer);
  }
  if (family && !fullReaderFontReady && WiFi.status() == WL_CONNECTED &&
      cjk_font_policy::shouldDownloadAutomatically(family, SETTINGS.cjkAutoFontSuppressed, SETTINGS.sdFontFamilyName,
                                                   SETTINGS.readerFontExplicit)) {
    auto download = makeUniqueNoThrow<FontDownloadActivity>(renderer, mappedInput, family);
    if (download) {
      startActivityForResult(std::move(download), [this](const ActivityResult&) { finish(); });
      return;
    }
  }

  // Return to previous page
  finish();
}

void LanguageSelectActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  // Content: the safe area minus the header band GUI.drawHeader paints.
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  // rowItems was built once in onEnter() and is reused here on every repaint.
  fui::ListProps props;
  props.items = rowItems;
  props.count = static_cast<uint16_t>(totalItems);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  // Label at the value's font size: both sides of the row read as one unit.
  // maxLines=2 also marks the style caller-owned (see textStyleUnset).
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}
