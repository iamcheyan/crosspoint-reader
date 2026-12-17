#pragma once

#include <array>

#include "activities/UiListActivity.h"

class FontLibraryActivity final : public UiListActivity {
 public:
  FontLibraryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;

 private:
  enum class Row { Chinese, English, Japanese, Installed, All, Count };
  std::array<freeink::ui::ListItem, static_cast<size_t>(Row::Count)> rows_{};

  int listCount() const override;
  const char* headerTitle() const override;
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void openCatalog(const char* scriptTag);
};
