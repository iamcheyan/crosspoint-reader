#pragma once
class GfxRenderer {
 public:
  enum Orientation { Portrait, LandscapeClockwise, PortraitInverted, LandscapeCounterClockwise };
  Orientation orientation = Portrait;
  Orientation getOrientation() const { return orientation; }
  void tapToLogical(float, float, int& x, int& y) const {
    x = 0;
    y = 0;
  }
  int getScreenWidth() const { return 480; }
  int getScreenHeight() const { return 800; }
  void clearScreen() {}
  int getLineHeight(int) const { return 12; }
  void drawCenteredText(int, int, const char*) {}
  void displayBuffer() {}
};
