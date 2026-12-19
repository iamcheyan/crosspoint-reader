#pragma once
#include <cstdint>
inline unsigned long fakeMillis = 0;
inline unsigned long millis() { return fakeMillis; }
class HalGPIO {
 public:
  enum : uint8_t { BTN_BACK, BTN_CONFIRM, BTN_LEFT, BTN_RIGHT, BTN_UP, BTN_DOWN, BTN_POWER, COUNT };
  bool down[COUNT] = {}, previous[COUNT] = {}, pressed[COUNT] = {}, released[COUNT] = {};
  void update() {
    for (int i = 0; i < COUNT; i++) {
      pressed[i] = down[i] && !previous[i];
      released[i] = !down[i] && previous[i];
      previous[i] = down[i];
    }
  }
  bool isPressed(uint8_t b) const { return down[b]; }
  bool wasPressed(uint8_t b) const { return pressed[b]; }
  bool wasReleased(uint8_t b) const { return released[b]; }
  bool isCapacitivePagePressed(uint8_t) const { return false; }
  bool x3 = true;
  bool deviceIsX3() const { return x3; }
  bool hasHomeKey() const { return false; }
  bool hasTouch() const { return false; }
  bool wasAnyPressed() const {
    for (bool b : pressed)
      if (b) return true;
    return false;
  }
  bool wasAnyReleased() const {
    for (bool b : released)
      if (b) return true;
    return false;
  }
  bool wasCapacitivePagePressed() const { return false; }
  bool wasHomeKeyTapped() const { return false; }
  bool wasHomeKeyLongPressed() const { return false; }
  bool wasHomeKeyPressed() const { return false; }
  bool wasTouchTap(float&, float&) const { return false; }
  bool wasTouchDown(float&, float&) const { return false; }
  bool wasTouchLongPress(float&, float&) const { return false; }
  bool isTouchHeldAt(float&, float&) const { return false; }
  bool isTouchTapCandidate(float&, float&, unsigned long&) const { return false; }
  bool wasTouchReleased() const { return false; }
  bool wasSwipe(float&, float&, float&, float&) const { return false; }
  void suppressTouchContact() const {}
  unsigned long getHeldTime() const { return 1234; }
  unsigned long getPowerButtonHeldTime() const { return 0; }
  unsigned long lastTouchHeldMs() const { return 0; }
};
