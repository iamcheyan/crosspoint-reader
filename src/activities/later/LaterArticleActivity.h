#pragma once

#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "later/LaterReadingCore.h"
#include "later/LaterReadingEpub.h"

class LaterArticleActivity final : public UiListActivity {
 public:
  LaterArticleActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, later::ArticleSummary article,
                       std::string jsonPath, bool openBody);
  void onEnter() override;

 protected:
  int listCount() const override;
  const char* headerTitle() const override;
  void drawFooter() override;
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override;

 private:
  struct RowStrings {
    std::string label;
    std::string subtitle;
    std::string value;
  };
  void rebuildRows();
  void openView(later::ArticleView view);
  void openPreparedView(const std::string& path);
  void toggleFavorite();

  const bool openBody_;
  later::ArticleSummary article_;
  std::string jsonPath_;
  std::string message_;
  std::vector<RowStrings> rowStrings_;
  std::vector<freeink::ui::ListItem> rows_;
};
