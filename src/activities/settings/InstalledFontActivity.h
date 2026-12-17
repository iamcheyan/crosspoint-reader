#pragma once

#include "FontInstaller.h"
#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

class InstalledFontActivity final : public UiListActivity {
 public:
  InstalledFontActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void render(RenderLock&& lock) override;

 private:
  FontInstaller installer_;
  OptionPopup actions_;
  char selectedName_[SdCardFontRegistry::FAMILY_NAME_CAPACITY]{};

  int listCount() const override;
  const char* headerTitle() const override;
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleCustomInput() override;
  static void provideRow(void* context, uint16_t index, freeink::ui::ListItem& item);
  void refresh();
  void useSelected();
  void confirmDelete();
  void deleteSelected();
};
