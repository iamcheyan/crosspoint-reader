#pragma once

#include <string>
#include <vector>

#include "activities/UiTabListActivity.h"
#include "components/OptionPopup.h"
#include "later/LaterReadingStore.h"

class LaterReadingActivity final : public UiTabListActivity {
 public:
  LaterReadingActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, bool cleanInitialRefresh = false);
  void resumeAt(std::string_view id) { resumeArticleId_ = id; }
  void onEnter() override;
  void prepareForSleep() override;
  void onExit() override;
  void render(RenderLock&& lock) override;
  bool preventAutoSleep() override { return busy_; }

 protected:
  int tabCount() const override { return 5; }
  int activeTab() const override { return tab_; }
  const char* tabLabel(int index) const override;
  freeink::ui::BitmapRef tabIcon(int index) const override;
  freeink::ui::TabIndicator tabIndicator(int index) const override;
  void onTabAction(int index) override;
  void stepTab(int direction) override;
  bool handleButtons() override;
  int listCount() const override;
  int initialSelection() const override {
    if (resumeArticleId_.empty()) return restoredSelection_;
    for (size_t row = 0; row < visibleArticles_.size(); ++row) {
      if (LATER_READING.articles()[visibleArticles_[row]].id == resumeArticleId_) return static_cast<int>(row) + 1;
    }
    return 0;
  }
  const char* headerTitle() const override;
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleCustomInput() override;
  void drawFooter() override;

 private:
  void openArticle(int index, bool openBody);
  void runLongPressAction(uint8_t action);
  void rebuildRows();
  void showSettings();
  void showCategories();
  void applySetting(bool saved, bool resetSelection);
  void showSyncConfirmation();
  void startSync();
  void runSync();
  void shutdownWifi();

  void buildReadingGrid(UiScreen& screen);
  int restoredSelection_ = 0;
  int categorySelection_ = 0;
  int tab_ = 0;
  bool categoryOpen_ = false;
  bool recentAscending_ = false;
  bool favoriteAscending_ = false;
  OptionPopup popup_;
  bool actionsActive_ = false;
  std::string filterSummary_;
  std::vector<std::string> subtitles_;
  std::vector<freeink::ui::ListItem> rows_;
  std::vector<size_t> visibleArticles_;
  std::string resumeArticleId_;
  std::string statusMessage_;
  std::string syncDetail_;
  bool busy_ = false;
  bool syncCompleted_ = false;
  bool syncResultVisible_ = false;
};
