#include "LaterArticleActivity.h"

#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "../RenderLock.h"
#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/reader/ReaderActivity.h"
#include "components/ReadingBar.h"
#include "components/UITheme.h"
#include "later/LaterReadingEpub.h"
#include "later/LaterReadingStore.h"
#include "later/LaterReadingText.h"

namespace fui = freeink::ui;

LaterArticleActivity::LaterArticleActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                           later::ArticleSummary article, std::string jsonPath, bool openBody)
    : UiListActivity("LaterArticle", renderer, mappedInput),
      openBody_(openBody),
      article_(std::move(article)),
      jsonPath_(std::move(jsonPath)) {}

void LaterArticleActivity::setPreparedSwitch(std::string target, std::string previous, int8_t english, int8_t ruby) {
  preparedTarget_ = std::move(target);
  preparedPrevious_ = std::move(previous);
  preparedEnglish_ = english;
  preparedRuby_ = ruby;
}

void LaterArticleActivity::onEnter() {
  // On X3 this activity is only a navigation bridge; skip allocating duplicate
  // list strings unless the menu UI is actually shown.
  if (!(gpio.deviceIsX3() && (openBody_ || !preparedTarget_.empty()))) rebuildRows();
  UiListActivity::onEnter();
  if (!preparedTarget_.empty()) {
    openPreparedView(preparedTarget_, preparedPrevious_, preparedEnglish_, false, false, preparedRuby_);
  } else if (openBody_) {
    openView(later::ArticleView::Body);
  }
}

void LaterArticleActivity::render(RenderLock&& lock) {
  // On X3 this activity is only a navigation bridge, never an article menu.
  if (gpio.deviceIsX3() && (openBody_ || !preparedTarget_.empty())) return;
  UiListActivity::render(std::move(lock));
}

int LaterArticleActivity::listCount() const { return static_cast<int>(rows_.size()); }

const char* LaterArticleActivity::headerTitle() const { return gpio.deviceIsX3() ? nullptr : article_.title.c_str(); }

void LaterArticleActivity::drawFooter() {
  if (!gpio.deviceIsX3()) return UiListActivity::drawFooter();
  readingBar::draw(renderer, message_.empty() ? article_.title.c_str() : message_.c_str());
}

void LaterArticleActivity::rebuildRows() {
  const size_t count = 6;
  std::vector<RowStrings> strings;
  strings.reserve(count);
  std::vector<fui::ListItem> rows;
  rows.reserve(count);
  auto add = [&](const char* label, std::string subtitle, std::string value) {
    strings.push_back({label ? std::string(label) : std::string(), std::move(subtitle), std::move(value)});
    fui::ListItem item;
    item.label = strings.back().label.c_str();
    rows.push_back(item);
  };
  using later::UiText;
  add(later::uiText(UiText::Body), later::categoryText(article_.category), {});
  add(later::uiText(UiText::Translation), {}, {});
  add(later::uiText(UiText::Vocabulary), {}, {});
  add(later::uiText(UiText::Grammar), {}, {});
  add(LATER_READING.isFavorite(article_.id) ? later::uiText(UiText::Unfavorite) : later::uiText(UiText::Favorite), {},
      {});
  rows.back().toggle = true;
  rows.back().toggleChecked = LATER_READING.isFavorite(article_.id);
  add(later::uiText(UiText::Summary), article_.summary, message_);
  rows.back().enabled = false;
  for (size_t i = 0; i < rows.size(); ++i) {
    rows[i].actionValue = static_cast<int16_t>(i);
    rows[i].label = strings[i].label.c_str();
    rows[i].subtitle = strings[i].subtitle.empty() ? nullptr : strings[i].subtitle.c_str();
    rows[i].value = strings[i].value.empty() ? nullptr : strings[i].value.c_str();
  }
  rowStrings_.swap(strings);
  rows_.swap(rows);
}

void LaterArticleActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int header = gpio.deviceIsX3() ? 0 : metrics.headerHeight;
  const int footer = gpio.deviceIsX3() ? readingBar::height(renderer) : metrics.buttonHintsHeight;
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(metrics.topPadding + header), 0, static_cast<int16_t>(footer), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListProps props;
  rows_.front().value =
      later::uiText(LATER_READING.rubyEnabled() ? later::UiText::ShowingRuby : later::UiText::HiddenRuby);
  props.items = rows_.data();
  props.count = static_cast<uint16_t>(rows_.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props);
  screen.list(props);
}

void LaterArticleActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  switch (index) {
    case 0:
      openView(later::ArticleView::Body);
      return;
    case 1:
      openView(later::ArticleView::Translation);
      return;
    case 2:
      openView(later::ArticleView::Vocabulary);
      return;
    case 3:
      openView(later::ArticleView::Grammar);
      return;
    case 4:
      toggleFavorite();
      return;
    default:
      return;
  }
}

void LaterArticleActivity::openView(const later::ArticleView view) {
  const bool ruby = view == later::ArticleView::Body && LATER_READING.rubyEnabled();
  const auto languageCode = LATER_READING.translationLanguage();
  const std::string epubPath = later::articleEpubPath(jsonPath_, article_, view, ruby, languageCode);
  if (view == later::ArticleView::Translation || !Storage.exists(epubPath.c_str())) {
    std::string error;
    if (!later::buildArticleEpub(jsonPath_, epubPath, view, ruby, languageCode, error)) {
      LOG_ERR("LATER", "EPUB generation failed: %s", error.c_str());
      if (gpio.deviceIsX3() && openBody_) {
        setResult(ReaderOpenFailure{});
        finish();
        return;
      }
      {
        RenderLock lock(*this);
        message_ = error == "translation-unavailable"   ? later::uiText(later::UiText::TranslationUnavailable)
                   : I18N.getLanguage() == Language::ZH ? error
                                                        : later::uiText(later::UiText::EpubFailed);
        rebuildRows();
      }
      requestUpdate();
      return;
    }
  }
  openPreparedView(epubPath);
}

void LaterArticleActivity::openPreparedView(const std::string& path, const std::string& recoveryPath,
                                            const int8_t recoveryEnglish, const bool restored,
                                            const bool settingsFailure, const int8_t recoveryRuby) {
  auto restorePrevious = [this, &recoveryPath, recoveryEnglish, recoveryRuby] {
    bool saved = true;
    {
      RenderLock lock(*this);
      if (recoveryEnglish >= 0) saved = LATER_READING.setTranslationEnglish(recoveryEnglish == 1);
      if (recoveryRuby >= 0) saved = LATER_READING.setRubyEnabled(recoveryRuby == 1) && saved;
    }
    openPreparedView(recoveryPath, {}, -1, true, !saved);
  };
  auto reader = ReaderActivity::create(renderer, mappedInput, path, false);
  if (!reader) {
    LOG_ERR("LATER", "Unable to allocate reader for article view");
    if (!recoveryPath.empty()) {
      restorePrevious();
      return;
    }
    if (!preparedTarget_.empty()) {
      activityManager.returnFromStandaloneArticle(article_.id, true);
      return;
    }
    if (gpio.deviceIsX3()) {
      setResult(ReaderOpenFailure{});
      finish();
      return;
    }
    {
      RenderLock lock(*this);
      message_ = later::uiText(later::UiText::EpubFailed);
      rebuildRows();
    }
    requestUpdate();
    return;
  }
  reader->setArticleParent();
  if (restored) reader->setRestoredViewFailure(settingsFailure);
  startActivityForResult(std::move(reader), [this, recoveryPath, recoveryEnglish,
                                             recoveryRuby](const ActivityResult& result) {
    // A view switch replaces only the reader, not the article/list stack.
    if (std::holds_alternative<FilePathResult>(result.data)) {
      const auto& next = std::get<FilePathResult>(result.data);
      openPreparedView(next.path, next.recoveryPath, next.recoveryEnglish, false, false, next.recoveryRuby);
      return;
    }
    if (std::holds_alternative<ReaderOpenFailure>(result.data) && !recoveryPath.empty()) {
      bool saved = true;
      {
        RenderLock lock(*this);
        if (recoveryEnglish >= 0) saved = LATER_READING.setTranslationEnglish(recoveryEnglish == 1);
        if (recoveryRuby >= 0) saved = LATER_READING.setRubyEnabled(recoveryRuby == 1) && saved;
      }
      openPreparedView(recoveryPath, {}, -1, true, !saved);
      return;
    }
    if (!preparedTarget_.empty()) {
      activityManager.returnFromStandaloneArticle(article_.id, std::holds_alternative<ReaderOpenFailure>(result.data));
      return;
    }
    if (gpio.deviceIsX3()) {
      if (std::holds_alternative<ReaderOpenFailure>(result.data)) setResult(ReaderOpenFailure{});
      finish();
      return;
    }
    {
      RenderLock lock(*this);
      if (std::holds_alternative<ReaderOpenFailure>(result.data)) message_ = later::uiText(later::UiText::EpubFailed);
      rebuildRows();
    }
    requestUpdate();
  });
}

void LaterArticleActivity::toggleFavorite() {
  using later::UiText;
  const bool wasFavorite = LATER_READING.isFavorite(article_.id);
  const bool saved = LATER_READING.toggleFavorite(article_.id);
  {
    RenderLock lock(*this);
    if (!saved) {
      message_ = later::uiText(UiText::SaveFailed);
    } else {
      message_ = wasFavorite ? later::uiText(UiText::Unfavorited) : later::uiText(UiText::Favorited);
    }
    rebuildRows();
  }
  requestUpdate();
}

void LaterArticleActivity::onBackButton() { finish(); }
