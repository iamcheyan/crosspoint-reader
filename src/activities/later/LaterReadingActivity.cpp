#include "LaterReadingActivity.h"

#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>
#include <esp_attr.h>

#include <algorithm>

#include "../RenderLock.h"
#include "LaterArticleActivity.h"
#include "MappedInputManager.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "components/icons/laterReadingIcons.h"
#include "components/icons/listIcons.h"
#include "components/icons/readerToolbarIcons.h"
#include "fontIds.h"
#include "later/LaterReadingSyncLog.h"
#include "later/LaterReadingText.h"

namespace fui = freeink::ui;

namespace {
constexpr unsigned long ACTION_HOLD_MS = 1000;
constexpr int FOOTER_LINES = 3;
struct ListResume {
  int selection;
  int category;
  int tab;
  bool categoryOpen;
  bool recentAscending;
  bool favoriteAscending;
  bool valid;
  char recentId[later::kMaxIdBytes + 1];
};
RTC_DATA_ATTR ListResume listResume{};
constexpr later::UiText SCOPES[] = {later::UiText::FilterAll, later::UiText::FilterFavorites,
                                    later::UiText::FilterLatest};

}  // namespace

LaterReadingActivity::LaterReadingActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                           const bool cleanInitialRefresh)
    : UiTabListActivity("LaterReading", renderer, mappedInput) {
  setCleanInitialRefresh(cleanInitialRefresh);
}

void LaterReadingActivity::onEnter() {
  std::string error;
  const bool loadSucceeded = LATER_READING.load(error);
  if (!loadSucceeded) {
    statusMessage_ = I18N.getLanguage() == Language::ZH ? error : later::uiText(later::UiText::LoadFailed);
  }
  const bool returningFromReader = gpio.deviceIsX3() && !resumeArticleId_.empty();
  const auto saved = listResume;
  listResume.valid = false;
  if (gpio.deviceIsX3() && saved.valid && saved.tab >= 0 && saved.tab < tabCount() && loadSucceeded) {
    tab_ = saved.tab;
    categorySelection_ = std::clamp(saved.category, 0, static_cast<int>(LATER_READING.categories().size()));
    categoryOpen_ = tab_ == 1 && saved.categoryOpen;
    recentAscending_ = saved.recentAscending;
    favoriteAscending_ = saved.favoriteAscending;
    if (!returningFromReader && tab_ == 0 && saved.recentId[0]) resumeArticleId_ = saved.recentId;
  }
  rebuildRows();
  if (returningFromReader && (tab_ > 2 || (tab_ == 1 && !categoryOpen_) || initialSelection() == 0)) {
    tab_ = 0;
    categoryOpen_ = false;
    rebuildRows();
  }
  if (saved.valid && gpio.deviceIsX3() && loadSucceeded)
    restoredSelection_ = std::clamp(saved.selection, 0, listCount());
  UiTabListActivity::onEnter();
  // A standalone reader restored after sleep has no article parent on its stack.
  if (returningFromReader && ringPos() > 0) openArticle(ringPos() - 1, false);
}

void LaterReadingActivity::prepareForSleep() {
  if (!gpio.deviceIsX3()) return;
  listResume = {ringPos(), categorySelection_, tab_, categoryOpen_, recentAscending_, favoriteAscending_, true, {}};
  if (tab_ == 0 && ringPos() > 0 && static_cast<size_t>(ringPos()) <= visibleArticles_.size()) {
    const auto& id = LATER_READING.articles()[visibleArticles_[ringPos() - 1]].id;
    snprintf(listResume.recentId, sizeof(listResume.recentId), "%s", id.c_str());
  }
}

void LaterReadingActivity::onExit() {
  shutdownWifi();
  Activity::onExit();
}

void LaterReadingActivity::shutdownWifi() {
  if (WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    WiFi.mode(WIFI_OFF);
  }
}

int LaterReadingActivity::listCount() const {
  if (gpio.deviceIsX3() && rows_.size() == 1 && !rows_.front().enabled) return 0;
  return static_cast<int>(rows_.size());
}

const char* LaterReadingActivity::tabLabel(int index) const {
  const bool zh = I18N.getLanguage() == Language::ZH;
  const bool ja = I18N.getLanguage() == Language::JA;
  static const char* const labels[][3] = {{"最近", "最近", "Recent"}, {"分类", "分類", "Category"}};
  if (index >= 2) return "";
  return labels[index][zh ? 0 : ja ? 1 : 2];
}

fui::BitmapRef LaterReadingActivity::tabIcon(int index) const {
  if (index == 2) return fui::bitmapFromIcon(favoriteAscending_ ? icon_later_star_up_24 : icon_later_star_down_24);
  if (index == 3) return fui::bitmapFromIcon(icon_refresh_cw_24);
  if (index == 4) return fui::bitmapFromIcon(icon_reader_contents_24);
  return {};
}

fui::TabIndicator LaterReadingActivity::tabIndicator(int index) const {
  if (index != tab_ || index != 0) return fui::TabIndicator::None;
  return recentAscending_ ? fui::TabIndicator::Up : fui::TabIndicator::Down;
}

void LaterReadingActivity::showSyncConfirmation() {
  const char* options[] = {tr(STR_NO), tr(STR_YES)};
  const char* question = I18N.getLanguage() == Language::ZH   ? "连接 Wi-Fi 并同步？"
                         : I18N.getLanguage() == Language::JA ? "Wi-Fi に接続して同期しますか？"
                                                              : "Connect to Wi-Fi and sync?";
  popup_.show(question, options, 2, 0, [this](int choice) {
    if (choice == 1) startSync();
  });
  requestUpdate();
}

void LaterReadingActivity::onTabAction(int index) {
  if (index < 0 || index >= tabCount()) return;
  if (index == 4) {
    onGoHome();
    return;
  }
  if (index == 3 && tab_ == 3) {
    showSyncConfirmation();
    return;
  }
  RenderLock lock(*this);
  tab_ = index;
  categoryOpen_ = false;
  rebuildRows();
  activeNav().requestSelection(0);
  requestUpdate();
}

void LaterReadingActivity::stepTab(const int direction) {
  RenderLock lock(*this);
  tab_ = (tab_ + direction + tabCount()) % tabCount();
  categoryOpen_ = false;
  rebuildRows();
  activeNav().requestSelection(0);
  requestUpdate();
}

bool LaterReadingActivity::handleButtons() {
  using Button = MappedInputManager::Button;
  if (mappedInput.wasLongPressed(Button::Confirm, ACTION_HOLD_MS)) {
    if (ringPos() == 0 && tab_ == 3) {
      if (gpio.deviceIsX3())
        stepTab(1);
      else
        onGoHome();
      return true;
    }
    if (ringPos() == 0 && (tab_ == 0 || tab_ == 2)) {
      RenderLock lock(*this);
      if (tab_ == 0)
        recentAscending_ = !recentAscending_;
      else
        favoriteAscending_ = !favoriteAscending_;
      rebuildRows();
      requestUpdate();
    }
    return true;
  }
  if (mappedInput.wasReleased(Button::Back)) {
    if (tab_ == 1 && categoryOpen_) {
      RenderLock lock(*this);
      categoryOpen_ = false;
      rebuildRows();
      moveRingTo(categorySelection_ + 1);
    } else if (ringPos() != 0)
      moveRingTo(0);
    if (gpio.deviceIsX3() && tab_ != 0)
      onTabAction(0);
    else if (!gpio.deviceIsX3())
      finish();
    return true;
  }
  if (mappedInput.wasReleased(Button::Confirm)) {
    if (ringPos() == 0) {
      if (tab_ == 3) {
        showSyncConfirmation();
      } else if (tab_ == 4) {
        if (gpio.deviceIsX3())
          moveRingTo(1);
        else
          onGoHome();
      } else {
        stepTab(1);
      }
    } else
      activateIndex(ringPos() - 1);
    return true;
  }
  return false;
}

const char* LaterReadingActivity::headerTitle() const { return nullptr; }

void LaterReadingActivity::rebuildRows() {
  const auto category = tab_ == 1 && categoryOpen_ ? LATER_READING.selectedCategory() : "all";
  const auto filter = tab_ == 2 ? later::Filter::Favorites : later::Filter::All;
  visibleArticles_ = later::filterArticleIndexes(LATER_READING.articles(), LATER_READING.favorites(), filter, category,
                                                 tab_ == 0 ? resumeArticleId_ : "");
  if (tab_ == 0 && visibleArticles_.size() > 10) {
    const auto& articles = LATER_READING.articles();
    const auto it = std::find_if(visibleArticles_.begin(), visibleArticles_.end(), [&](size_t i) {
      return !resumeArticleId_.empty() && articles[i].id == resumeArticleId_;
    });
    const bool preserve = it != visibleArticles_.end() && it >= visibleArticles_.begin() + 10;
    const size_t resumeIndex = preserve ? *it : 0;
    visibleArticles_.resize(10);
    if (preserve) visibleArticles_.back() = resumeIndex;
  }
  if (tab_ == 2) {
    const auto& favorites = LATER_READING.favorites();
    std::sort(visibleArticles_.begin(), visibleArticles_.end(), [&](size_t a, size_t b) {
      return std::find(favorites.begin(), favorites.end(), LATER_READING.articles()[a].id) >
             std::find(favorites.begin(), favorites.end(), LATER_READING.articles()[b].id);
    });
  }
  if ((tab_ == 0 && recentAscending_) || (tab_ == 2 && favoriteAscending_))
    std::reverse(visibleArticles_.begin(), visibleArticles_.end());
  filterSummary_ =
      category == "all" || category.empty() ? later::uiText(later::UiText::CategoryAll) : later::categoryText(category);
  rows_.clear();
  subtitles_.clear();
  if (tab_ == 4 && gpio.deviceIsX3()) {
    for (const auto* label : {tr(STR_BROWSE_FILES), tr(STR_LIBRARY), tr(STR_SETTINGS_TITLE)}) {
      rows_.emplace_back().label = label;
    }
    return;
  }
  if (tab_ == 3 || tab_ == 4) return;
  if (tab_ == 1 && !categoryOpen_) {
    auto& all = rows_.emplace_back();
    all.label = later::uiText(later::UiText::CategoryAll);
    for (const auto& name : LATER_READING.categories()) {
      auto& row = rows_.emplace_back();
      row.actionValue = static_cast<int16_t>(rows_.size() - 1);
      row.label = later::categoryText(name);
    }
    return;
  }
  if (visibleArticles_.empty()) {
    auto& empty = rows_.emplace_back();
    empty.label = LATER_READING.articles().empty()
                      ? tr(STR_LATER_EMPTY)
                      : (syncCompleted_ ? later::uiText(later::UiText::NoArticlesMatched) : tr(STR_LATER_NO_MATCH));
    empty.enabled = false;
    return;
  }
  rows_.reserve(visibleArticles_.size());
  subtitles_.reserve(visibleArticles_.size());
  for (const size_t articleIndex : visibleArticles_) {
    const auto& article = LATER_READING.articles()[articleIndex];
    auto& subtitle = subtitles_.emplace_back(later::categoryText(article.category));
    if (!gpio.deviceIsX3()) subtitle = article.date + " · " + subtitle;
    if (LATER_READING.isFavorite(article.id)) subtitle = "★ " + subtitle;
    auto& row = rows_.emplace_back();
    row.actionValue = static_cast<int16_t>(rows_.size() - 1);
    row.label = article.title.c_str();
    row.subtitle = subtitle.c_str();
  }
}

void LaterReadingActivity::buildScreen(UiScreen& screen) {
  if (gpio.deviceIsX3() && !mappedInput.hasTouch()) {
    buildReadingGrid(screen);
    return;
  }
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int footer = metrics.buttonHintsHeight + FOOTER_LINES * renderer.getLineHeight(SMALL_FONT_ID);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(metrics.topPadding), 0, static_cast<int16_t>(footer), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  buildTabBar(screen);
  fui::ListProps props;
  props.items = rows_.data();
  props.count = static_cast<uint16_t>(rows_.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncTabListViewport(screen, props);
  screen.list(props);
}

void LaterReadingActivity::activateIndex(const int index) {
  if (busy_ || index < 0) return;
  if (tab_ == 4 && gpio.deviceIsX3()) {
    switch (index) {
      case 0:
        activityManager.goToFileBrowser();
        break;
      case 1:
        activityManager.goToLibrary();
        break;
      case 2:
        activityManager.goToSettings();
        break;
    }
    return;
  }
  if (tab_ == 1 && !categoryOpen_) {
    if (static_cast<size_t>(index) > LATER_READING.categories().size()) return;
    if (!LATER_READING.setSelectedCategory(index == 0 ? "all" : LATER_READING.categories()[index - 1])) {
      statusMessage_ = tr(STR_LATER_SAVE_FAILED);
      requestUpdate();
      return;
    }
    RenderLock lock(*this);
    categorySelection_ = index;
    categoryOpen_ = true;
    rebuildRows();
    moveRingTo(listCount() ? 1 : 0);
    return;
  }
  openArticle(index, gpio.deviceIsX3());
}

void LaterReadingActivity::openArticle(const int index, const bool openBody) {
  if (static_cast<size_t>(index) >= visibleArticles_.size()) return;
  app.clearTapFlash();
  const auto& article = LATER_READING.articles()[visibleArticles_[index]];
  auto detail = makeUniqueNoThrow<LaterArticleActivity>(renderer, mappedInput, article,
                                                        LATER_READING.sourceJsonPath(article), openBody);
  if (!detail) {
    LOG_ERR("LATER", "OOM opening article details");
    return;
  }
  startActivityForResult(std::move(detail), [this, index](const ActivityResult&) {
    {
      RenderLock lock(*this);
      rebuildRows();
      activeNav().requestSelection(std::min(index + 1, listCount()));
    }
    requestUpdate();
  });
}

void LaterReadingActivity::render(RenderLock&& lock) {
  if (popup_.isActive()) {
    renderer.clearScreen();
    drawChrome();
    popup_.processRender(renderer, mappedInput);
    return;
  }
  UiTabListActivity::render(std::move(lock));
}

void LaterReadingActivity::drawFooter() {
  if (gpio.deviceIsX3() && !mappedInput.hasTouch()) return;
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int line = renderer.getLineHeight(SMALL_FONT_ID);
  const int bottom = renderer.getScreenHeight() - metrics.buttonHintsHeight;
  if (busy_ || syncResultVisible_) {
    const int centerY = renderer.getScreenHeight() / 2;
    const int line = renderer.getLineHeight(SMALL_FONT_ID);
    renderer.drawCenteredText(SMALL_FONT_ID, centerY - line, statusMessage_.c_str());
    if (!syncDetail_.empty())
      UITheme::drawCenteredWrappedText(renderer, Rect{0, centerY + 2, renderer.getScreenWidth(), line * 3},
                                       SMALL_FONT_ID, syncDetail_.c_str(), 3);
    if (busy_) return;
  }
  const auto hints = mappedInput.mapLabels(tr(STR_BACK), tr(STR_OPEN), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
  if (!statusMessage_.empty() && !syncResultVisible_)
    renderer.drawCenteredText(SMALL_FONT_ID, bottom - line, statusMessage_.c_str());
}

bool LaterReadingActivity::handleCustomInput() {
  using Button = MappedInputManager::Button;
  if (syncResultVisible_ && gpio.deviceIsX3() && !busy_) {
    if (mappedInput.wasReleased(Button::Back) || mappedInput.wasReleased(Button::Confirm) ||
        mappedInput.wasReleased(Button::NavNext) || mappedInput.wasReleased(Button::NavPrevious) ||
        mappedInput.wasReleased(Button::Up) || mappedInput.wasReleased(Button::Down)) {
      RenderLock lock(*this);
      syncResultVisible_ = false;
      syncDetail_.clear();
      statusMessage_.clear();
      requestUpdate();
    }
    return true;
  }
  if (popup_.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  if (gpio.deviceIsX3() && !busy_) {
    if (mappedInput.wasLongPressed(Button::Up, ACTION_HOLD_MS)) {
      runLongPressAction(SETTINGS.laterReadingLeftLongPressAction);
      return true;
    }
    if (mappedInput.wasLongPressed(Button::Down, ACTION_HOLD_MS)) {
      runLongPressAction(SETTINGS.laterReadingRightLongPressAction);
      return true;
    }
    if (mappedInput.wasPressed(Button::Up) || mappedInput.isPressed(Button::Up) ||
        mappedInput.wasPressed(Button::Down) || mappedInput.isPressed(Button::Down))
      return true;
    if (mappedInput.wasReleased(Button::Up)) {
      stepTab(-1);
      return true;
    }
    if (mappedInput.wasReleased(Button::Down)) {
      stepTab(1);
      return true;
    }
  }
  return false;
}

void LaterReadingActivity::runLongPressAction(const uint8_t action) {
  switch (action) {
    case CrossPointSettings::X3_LR_LONG_PRESS_FAVORITES:
      onTabAction(2);
      break;
    case CrossPointSettings::X3_LR_LONG_PRESS_SYNC:
      if (tab_ != 3) onTabAction(3);
      showSyncConfirmation();
      break;
    case CrossPointSettings::X3_LR_LONG_PRESS_MENU:
      onTabAction(4);
      moveRingTo(1);
      break;
    case CrossPointSettings::X3_LR_LONG_PRESS_DISABLED:
    default:
      break;
  }
}
void LaterReadingActivity::showSettings() {
  using later::UiText;
  const auto ruby = LATER_READING.rubyEnabled() ? UiText::ShowingRuby : UiText::HiddenRuby;
  const std::string rubyLabel = std::string(later::uiText(UiText::Ruby)) + ": " + later::uiText(ruby);
  const std::string scopeLabel = std::string(later::uiText(UiText::Filter)) + ": " +
                                 later::uiText(SCOPES[static_cast<size_t>(LATER_READING.filter())]);
  const std::string languageLabel = std::string(later::uiText(UiText::TranslationLanguage)) + ": " +
                                    (std::string(LATER_READING.translationLanguage()) == "en" ? "English" : "中文");
  const char* options[] = {rubyLabel.c_str(), scopeLabel.c_str(), languageLabel.c_str()};
  popup_.show(tr(STR_SETTINGS_TITLE), options, 3, 0, [this](int choice) {
    if (choice == 0) {
      applySetting(LATER_READING.setRubyEnabled(!LATER_READING.rubyEnabled()), false);
      return;
    }
    if (choice == 2) {
      const char* languages[] = {"中文", "English"};
      const int selected = std::string(LATER_READING.translationLanguage()) == "en" ? 1 : 0;
      popup_.show(later::uiText(UiText::TranslationLanguage), languages, 2, selected, [this](int language) {
        if (language >= 0 && language < 2) applySetting(LATER_READING.setTranslationEnglish(language == 1), false);
      });
      return;
    }
    if (choice != 1) return;
    const char* scopes[] = {later::uiText(SCOPES[0]), later::uiText(SCOPES[1]), later::uiText(SCOPES[2])};
    popup_.show(later::uiText(UiText::Filter), scopes, std::size(scopes), static_cast<int>(LATER_READING.filter()),
                [this](int scope) { applySetting(LATER_READING.setFilter(static_cast<later::Filter>(scope)), true); });
  });
}

void LaterReadingActivity::showCategories() {
  const auto& categories = LATER_READING.categories();
  const auto current = LATER_READING.selectedCategory();
  std::vector<const char*> options;
  options.reserve(categories.size() + 1);
  options.push_back(later::uiText(later::UiText::CategoryAll));
  int selected = 0;
  for (const auto& category : categories) {
    if (category == current) selected = static_cast<int>(options.size());
    options.push_back(later::categoryText(category));
  }
  popup_.show(later::uiText(later::UiText::Category), options.data(), options.size(), selected, [this](int choice) {
    applySetting(LATER_READING.setSelectedCategory(choice == 0 ? "all" : LATER_READING.categories()[choice - 1]), true);
  });
}

void LaterReadingActivity::applySetting(bool saved, bool resetSelection) {
  RenderLock lock(*this);
  statusMessage_ = saved ? "" : tr(STR_LATER_SAVE_FAILED);
  if (saved && resetSelection) {
    resumeArticleId_.clear();
    rebuildRows();
    activeNav().requestSelection(0);
  }
}

void LaterReadingActivity::startSync() {
  later::beginSyncLog();
  syncCompleted_ = false;
  WiFi.mode(WIFI_STA);
  auto wifi = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput, true, false);
  if (!wifi) {
    later::syncLogLine("wifi: failed (activity allocation)");
    later::syncLogLine("result=failed phase=wifi");
    later::syncLogLine("sync end");
    shutdownWifi();
    {
      RenderLock lock(*this);
      statusMessage_ = later::uiText(later::UiText::SyncFailed);
      syncDetail_.clear();
      syncResultVisible_ = true;
    }
    requestUpdate();
    return;
  }
  wifi->setConnectionObserver(
      [](bool connected) { later::syncLogLine(connected ? "wifi: connected" : "wifi: connection failed"); });
  startActivityForResult(std::move(wifi), [this](const ActivityResult& result) {
    if (result.isCancelled) {
      later::syncLogLine("wifi: cancelled");
      later::syncLogLine("result=cancelled phase=wifi");
      later::syncLogLine("sync end");
      shutdownWifi();
      return;
    }
    runSync();
  });
}

void LaterReadingActivity::runSync() {
  {
    RenderLock lock(*this);
    busy_ = true;
    syncResultVisible_ = false;
    syncDetail_.clear();
    statusMessage_ = later::uiText(later::UiText::SyncProgress);
    // Row labels borrow the catalog strings replaced by sync.
    std::vector<freeink::ui::ListItem>().swap(rows_);
    std::vector<std::string>().swap(subtitles_);
    std::vector<size_t>().swap(visibleArticles_);
  }
  requestUpdateAndWait();
  {
    RenderLock lock(*this);
    if (auto* fontCache = renderer.getFontCacheManager()) {
      fontCache->releaseSdFontCaches();
      LOG_DBG("LATER", "Free heap after SD font cache release: %u bytes", ESP.getFreeHeap());
    }
  }

  std::string error;
  const bool ok = LATER_READING.sync(
      [this](const size_t current, const size_t total, const later::LaterReadingStore::SyncStage stage) {
        later::UiText text = later::UiText::IndexDownload;
        switch (stage) {
          case later::LaterReadingStore::SyncStage::IndexDownload:
            break;
          case later::LaterReadingStore::SyncStage::IndexValidation:
            text = later::UiText::IndexValidation;
            break;
          case later::LaterReadingStore::SyncStage::ArticleDownload:
            text = later::UiText::ArticleDownload;
            break;
          case later::LaterReadingStore::SyncStage::CatalogValidation:
            text = later::UiText::CatalogValidation;
            break;
          case later::LaterReadingStore::SyncStage::Publication:
            text = later::UiText::Publication;
            break;
        }
        later::syncLogLine(later::uiText(text));
        if (stage == later::LaterReadingStore::SyncStage::ArticleDownload) {
          char progressLine[64];
          snprintf(progressLine, sizeof(progressLine), "文章进度：%u/%u", static_cast<unsigned>(current),
                   static_cast<unsigned>(total));
          later::syncLogLine(progressLine);
        }
        {
          RenderLock lock(*this);
          statusMessage_ = later::uiText(text);
          syncDetail_.clear();
          if (stage == later::LaterReadingStore::SyncStage::ArticleDownload)
            syncDetail_ = std::to_string(current) + "/" + std::to_string(total);
          else if (stage == later::LaterReadingStore::SyncStage::Publication)
            syncDetail_ = std::to_string(total) + " " + later::uiText(later::UiText::SyncArticleCount);
        }
        requestUpdateAndWait();
        // Progress rendering may reload SD font caches needed by TLS.
        {
          RenderLock lock(*this);
          if (auto* fontCache = renderer.getFontCacheManager()) fontCache->releaseSdFontCaches();
        }
      },
      error, nullptr);
  LOG_INF("LATER", "Sync UI result=%s total=%u", ok ? "success" : "failed",
          static_cast<unsigned>(LATER_READING.articles().size()));
  const bool filtersSaved = !ok || LATER_READING.resetFiltersForSync();
  char uiLog[128];
  {
    RenderLock lock(*this);
    busy_ = false;
    syncCompleted_ = ok;
    syncResultVisible_ = true;
    if (ok) {
      tab_ = 0;
      categoryOpen_ = false;
      resumeArticleId_.clear();
      statusMessage_ = later::uiText(filtersSaved ? later::UiText::SyncSuccess : later::UiText::SyncResetUnsaved);
      syncDetail_ =
          std::to_string(LATER_READING.articles().size()) + " " + later::uiText(later::UiText::SyncArticleCount);
    } else {
      statusMessage_ = later::uiText(later::UiText::SyncFailed);
      syncDetail_ = error;
    }
    rebuildRows();
    snprintf(uiLog, sizeof(uiLog), "ui: total=%u visible=%u scope=%u category=%s resume=%s settings=%s",
             static_cast<unsigned>(LATER_READING.articles().size()), static_cast<unsigned>(visibleArticles_.size()),
             static_cast<unsigned>(LATER_READING.filter()),
             LATER_READING.selectedCategory() == "all" ? "all" : "filtered", resumeArticleId_.empty() ? "no" : "yes",
             LATER_READING.filtersPending() ? "pending" : (ok ? "saved" : "unchanged"));
    if (ok) activeNav().requestSelection(0);
  }
  later::syncLogLine(uiLog);
  later::syncLogLine("sync end");
  shutdownWifi();
  requestUpdate();
}
