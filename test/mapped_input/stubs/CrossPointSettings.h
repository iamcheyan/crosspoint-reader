#pragma once
#include <cstdint>
struct CrossPointSettings {
  enum { PREV_NEXT, NEXT_PREV, PREV_PREV, NEXT_NEXT, SIDE_BUTTONS_DISABLED };
  enum {
    IGNORE,
    SLEEP,
    PAGE_TURN,
    FORCE_REFRESH,
    FOOTNOTES,
    PWR_CONFIRM,
    CREATE_CLIPPING,
    PWR_BOOKMARK,
    PWR_SYNC,
    PWR_READER_MENU,
    PWR_FRONTLIGHT
  };
  enum { VIBRATION_OFF, VIBRATION_TOUCH_PAGE };
  uint8_t frontButtonBack = 0, frontButtonConfirm = 1, frontButtonLeft = 2, frontButtonRight = 3;
  int sideButtonLayout = PREV_NEXT, vibration = VIBRATION_OFF, hapticIntensity = 0;
  int homeButtonTapAction = 0, homeButtonDoubleTapAction = 0, homeButtonLongPressAction = 0;
  int shortPwrBtn = IGNORE, doublePwrBtn = IGNORE;
  bool frontButtonFollowOrientation = false, sideButtonFollowOrientation = false;
  unsigned long getPowerButtonDuration() const { return 800; }
  static bool hasPowerDoubleClick() { return false; }
};
inline CrossPointSettings settings;
#define SETTINGS settings
