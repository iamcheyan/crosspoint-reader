#include "InstalledFontActivity.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "SdCardFontSystem.h"
#include "activities/util/ConfirmationActivity.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

InstalledFontActivity::InstalledFontActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("InstalledFonts", renderer, mappedInput), installer_(sdFontSystem.registry()) {}

void InstalledFontActivity::onEnter() {
  UiListActivity::onEnter();
  refresh();
}

int InstalledFontActivity::listCount() const { return 1 + sdFontSystem.registry().getFamilyCount(); }

const char* InstalledFontActivity::headerTitle() const { return tr(STR_INSTALLED_FONTS); }

void InstalledFontActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                               static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListProps props;
  props.rowProvider = &InstalledFontActivity::provideRow;
  props.rowProviderCtx = this;
  props.count = static_cast<uint16_t>(listCount());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props);
  screen.list(props);
}

void InstalledFontActivity::provideRow(void*, const uint16_t index, fui::ListItem& item) {
  item.actionValue = static_cast<int16_t>(index);
  if (index == 0) {
    item.label = tr(STR_NOTO_SANS);
    if (SETTINGS.sdFontFamilyName[0] == '\0') item.value = tr(STR_SELECTED);
    return;
  }
  const auto& families = sdFontSystem.registry().getFamilies();
  if (index > families.size()) return;
  const auto& family = families[index - 1];
  item.label = family.name.c_str();
  if (family.name == SETTINGS.sdFontFamilyName) item.value = tr(STR_SELECTED);
}

void InstalledFontActivity::activateIndex(const int index) {
  if (actions_.isActive() || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  if (index == 0) {
    {
      RenderLock lock(*this);
      SETTINGS.sdFontFamilyName[0] = '\0';
      SETTINGS.fontFamily = CrossPointSettings::NOTOSANS;
      SETTINGS.readerFontExplicit = true;
      sdFontSystem.ensureLoaded(renderer, /*retryUnavailable=*/false);
    }
    SETTINGS.saveToFile();
    requestUpdate();
    return;
  }
  const auto& family = sdFontSystem.registry().getFamilies()[index - 1];
  if (family.name.size() >= sizeof(selectedName_)) return;
  std::snprintf(selectedName_, sizeof(selectedName_), "%s", family.name.c_str());
  // The installer removes family directories, not loose vector font files.
  const bool deletable = !family.loose && FontInstaller::isValidFamilyName(selectedName_);
  const char* options[] = {tr(STR_USE_FONT), tr(STR_DELETE), tr(STR_CANCEL)};
  if (!deletable) options[1] = options[2];
  actions_.show(tr(STR_FONT_FAMILY), selectedName_, options, deletable ? 3 : 2, 0,
                [this, deletable](const int option) {
                  if (option == 0) useSelected();
                  if (option == 1 && deletable) confirmDelete();
                });
  requestUpdate();
}

bool InstalledFontActivity::handleCustomInput() {
  return actions_.handleInput(mappedInput, [this] { requestUpdate(); });
}

void InstalledFontActivity::render(RenderLock&& lock) {
  if (actions_.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

void InstalledFontActivity::refresh() {
  RenderLock lock(*this);
  sdFontSystem.refreshRegistry();
}

void InstalledFontActivity::useSelected() {
  if (std::strlen(selectedName_) >= sizeof(SETTINGS.sdFontFamilyName) ||
      !sdFontSystem.registry().findFamily(selectedName_)) return;
  {
    RenderLock lock(*this);
    std::snprintf(SETTINGS.sdFontFamilyName, sizeof(SETTINGS.sdFontFamilyName), "%s", selectedName_);
    SETTINGS.readerFontExplicit = true;
    sdFontSystem.ensureLoaded(renderer, /*retryUnavailable=*/false);
  }
  SETTINGS.saveToFile();
  requestUpdate();
}

void InstalledFontActivity::confirmDelete() {
  auto confirmation = makeUniqueNoThrow<ConfirmationActivity>(renderer, mappedInput, tr(STR_DELETE), selectedName_);
  if (!confirmation) {
    LOG_ERR("FONT", "OOM opening font delete confirmation");
    return;
  }
  startActivityForResult(std::move(confirmation), [this](const ActivityResult& result) {
    if (!result.isCancelled) deleteSelected();
    requestUpdate();
  });
}

void InstalledFontActivity::deleteSelected() {
  const auto* family = sdFontSystem.registry().findFamily(selectedName_);
  if (!family || family->loose || !FontInstaller::isValidFamilyName(selectedName_)) return;
  FontInstaller::Error result;
  {
    RenderLock lock(*this);
    sdFontSystem.releaseForStorage(renderer);
    result = installer_.deleteFamily(selectedName_, true);
    sdFontSystem.refreshRegistry();
    sdFontSystem.ensureLoaded(renderer);
    sdFontSystem.applyUiFont(renderer, SETTINGS.uiFontFamilyName);
  }
  if (result != FontInstaller::Error::OK) {
    const char* options[] = {tr(STR_DONE)};
    actions_.showMessage("", tr(STR_ERROR_GENERAL_FAILURE), options, 1, 0, nullptr);
  }
}
