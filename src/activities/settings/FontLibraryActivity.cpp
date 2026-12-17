#include "FontLibraryActivity.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include "CrossPointSettings.h"
#include "FontDownloadActivity.h"
#include "InstalledFontActivity.h"
#include "SdCardFontSystem.h"
#include "components/UITheme.h"

FontLibraryActivity::FontLibraryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("FontLibrary", renderer, mappedInput) {}

void FontLibraryActivity::onEnter() {
  UiListActivity::onEnter();
  static constexpr StrId LABELS[] = {StrId::STR_FONT_CHINESE, StrId::STR_FONT_ENGLISH, StrId::STR_FONT_JAPANESE,
                                     StrId::STR_INSTALLED_FONTS, StrId::STR_ALL_FONTS};
  for (size_t i = 0; i < rows_.size(); ++i) {
    rows_[i].label = I18N.get(LABELS[i]);
    rows_[i].actionValue = static_cast<int16_t>(i);
  }
}

int FontLibraryActivity::listCount() const { return static_cast<int>(Row::Count); }

const char* FontLibraryActivity::headerTitle() const { return tr(STR_FONT_LIBRARY); }

void FontLibraryActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(freeink::ui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight),
                                                        0, static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  auto& installed = rows_[static_cast<size_t>(Row::Installed)];
  installed.value = SETTINGS.sdFontFamilyName[0] ? SETTINGS.sdFontFamilyName : tr(STR_NOTO_SANS);
  freeink::ui::ListProps props;
  props.items = rows_.data();
  props.count = static_cast<uint16_t>(rows_.size());
  props.action = ACTION_ROW;
  props.inputMask = freeink::ui::InputTouch;
  syncListViewport(screen, props);
  screen.list(props);
}

void FontLibraryActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  switch (static_cast<Row>(index)) {
    case Row::Chinese:
      openCatalog("chinese");
      return;
    case Row::English:
      openCatalog("latin");
      return;
    case Row::Japanese:
      openCatalog("japanese");
      return;
    case Row::Installed: {
      auto activity = makeUniqueNoThrow<InstalledFontActivity>(renderer, mappedInput);
      if (!activity) {
        LOG_ERR("FONT", "OOM opening installed fonts");
        return;
      }
      startActivityForResult(std::move(activity), [this](const ActivityResult&) { requestUpdate(); });
      return;
    }
    case Row::All:
      openCatalog(nullptr);
      return;
    case Row::Count:
      return;
  }
}

void FontLibraryActivity::openCatalog(const char* scriptTag) {
  auto activity = makeUniqueNoThrow<FontDownloadActivity>(renderer, mappedInput, nullptr, scriptTag);
  if (!activity) {
    LOG_ERR("FONT", "OOM opening font catalog");
    return;
  }
  startActivityForResult(std::move(activity), [this](const ActivityResult&) { requestUpdate(); });
}
