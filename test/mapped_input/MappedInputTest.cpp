#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "CrossPointSettings.h"
#include "GfxRenderer.h"
#include "MappedInputManager.h"

using B = MappedInputManager::Button;
static const char* current;
#define CHECK(expr)                                                                \
  do {                                                                             \
    if (!(expr)) {                                                                 \
      std::fprintf(stderr, "FAIL %s:%d: expected %s\n", current, __LINE__, #expr); \
      return false;                                                                \
    }                                                                              \
  } while (0)

struct Fixture {
  HalGPIO gpio;
  GfxRenderer renderer;
  MappedInputManager input{gpio, renderer};
  Fixture(int target) {
    settings = CrossPointSettings{};
    uint8_t* roles[] = {&settings.frontButtonBack, &settings.frontButtonConfirm, &settings.frontButtonLeft,
                        &settings.frontButtonRight};
    *roles[0] = static_cast<uint8_t>(target);
    *roles[target] = HalGPIO::BTN_BACK;
    fakeMillis = 0;
    input.setX3HomeGestureEnabled(true);
  }
  void frame(unsigned long time, bool first, bool other = false) {
    fakeMillis = time;
    gpio.down[HalGPIO::BTN_BACK] = first;
    gpio.down[HalGPIO::BTN_UP] = other;
    input.update();
  }
};

static bool mapping(int target) {
  Fixture f(target);
  const B roles[] = {B::Back, B::Confirm, B::Left, B::Right};
  B role = roles[target];
  CHECK(f.input.x3ReplayTargets(role));
  f.frame(100, true);
  CHECK(!f.input.wasPressed(role));
  CHECK(!f.input.isPressed(role));
  f.frame(250, false);
  CHECK(f.input.wasPressed(role));
  for (int i = 0; i < 4; ++i)
    if (i != target) CHECK(!f.input.wasPressed(roles[i]));
  CHECK(f.input.isPressed(role));
  CHECK(!f.input.wasReleased(role));
  CHECK(f.input.getHeldTime(role) == 0);
  if (target == 2) CHECK(f.input.wasPressed(B::NavPrevious) && f.input.x3ReplayTargets(B::NavPrevious));
  if (target == 3) CHECK(f.input.wasPressed(B::NavNext) && f.input.x3ReplayTargets(B::NavNext));
  auto press = f.input.x3HomeReplayToken();
  CHECK(press != 0);
  f.frame(251, false);
  CHECK(f.input.x3HomeReplayToken() == press && f.input.wasPressed(role));
  f.input.acknowledgeX3HomeReplay(press);
  CHECK(f.input.wasReleased(role));
  CHECK(f.input.getHeldTime(role) == 150);
  auto release = f.input.x3HomeReplayToken();
  CHECK(release != 0 && release != press);
  f.frame(252, false);
  CHECK(f.input.x3HomeReplayToken() == release && f.input.wasReleased(role));
  f.input.acknowledgeX3HomeReplay(press);
  CHECK(f.input.x3HomeReplayToken() == release && f.input.wasReleased(role));
  if (target == 2) CHECK(f.input.wasReleased(B::NavPrevious));
  if (target == 3) CHECK(f.input.wasReleased(B::NavNext));
  f.input.acknowledgeX3HomeReplay(release);
  f.frame(253, false);
  CHECK(!f.input.wasReleased(role));
  return true;
}

static bool simultaneous() {
  Fixture f(3);
  f.frame(100, true, true);
  f.frame(200, false, false);
  CHECK(f.input.wasPressed(B::Right));
  CHECK(f.input.wasReleased(B::Up));
  CHECK(f.input.wasReleased(B::NavPrevious));
  CHECK(!f.input.wasReleased(B::Right));
  f.input.acknowledgeX3HomeReplay(f.input.x3HomeReplayToken());
  CHECK(f.input.wasReleased(B::Right));
  CHECK(f.input.wasReleased(B::Up));
  return true;
}

static bool suppression() {
  Fixture f(3);
  f.frame(100, false, true);
  CHECK(f.input.wasLongPressed(B::Up, 10));
  f.frame(200, true, true);
  f.frame(300, false, true);
  auto press = f.input.x3HomeReplayToken();
  f.input.acknowledgeX3HomeReplay(press);
  auto release = f.input.x3HomeReplayToken();
  f.frame(301, false, false);
  CHECK(f.input.consumeSuppressedRelease());
  CHECK(f.input.x3HomeReplayToken() == release);
  CHECK(f.input.wasReleased(B::Right));
  CHECK(!f.input.consumeSuppressedRelease());
  f.input.acknowledgeX3HomeReplay(release);
  return true;
}

static bool suppress_replay() {
  Fixture f(3);
  f.frame(100, true);
  f.frame(200, false);
  CHECK(f.input.wasLongPressed(B::NavNext, 0));
  f.input.acknowledgeX3HomeReplay(f.input.x3HomeReplayToken());
  CHECK(f.input.wasReleased(B::NavNext));
  CHECK(f.input.consumeSuppressedRelease());
  CHECK(f.input.x3HomeReplayToken() == 0);
  CHECK(!f.input.consumeSuppressedRelease());
  return true;
}

static bool swapped_alias() {
  Fixture f(2);
  settings.frontButtonFollowOrientation = true;
  f.renderer.orientation = GfxRenderer::PortraitInverted;
  CHECK(f.input.x3ReplayTargets(B::NavNext));
  CHECK(!f.input.x3ReplayTargets(B::NavPrevious));
  f.frame(100, true);
  f.frame(200, false);
  CHECK(f.input.wasPressed(B::NavNext));
  CHECK(!f.input.wasPressed(B::NavPrevious));
  f.input.acknowledgeX3HomeReplay(f.input.x3HomeReplayToken());
  CHECK(f.input.wasReleased(B::NavNext));
  return true;
}

int main() {
  int failures = 0;
  const char* names[] = {"first_to_back", "first_to_confirm", "first_to_left", "first_to_right"};
  for (int i = 0; i < 4; i++) {
    current = names[i];
    if (!mapping(i))
      ++failures;
    else
      std::printf("PASS %s\n", current);
  }
  struct Case {
    const char* name;
    bool (*run)();
  };
  const Case cases[] = {{"same_frame_other_release", simultaneous},
                        {"suppressed_other_release_keeps_replay", suppression},
                        {"suppressed_replay_release", suppress_replay},
                        {"swapped_nav_alias", swapped_alias}};
  for (auto c : cases) {
    current = c.name;
    if (!c.run())
      ++failures;
    else
      std::printf("PASS %s\n", current);
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
