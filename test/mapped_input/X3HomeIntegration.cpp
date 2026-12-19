#include <atomic>
#include <cassert>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "CrossPointSettings.h"
#include "GfxRenderer.h"
#include "MappedInputManager.h"

#define LOG_ERR(...) ((void)0)
#define LOG_DBG(...) ((void)0)
constexpr int SMALL_FONT_ID = 0, STR_MEMORY_ERROR = 0, STR_RETRY = 1, eIncrement = 0;
const char* tr(int) { return ""; }
void xTaskNotify(void*, int, int) {}
struct BoardConfig {
  static bool isEegoA4() { return false; }
};
namespace HeaderBackTapTarget {
bool contains(int, int) { return false; }
void clear() {}
}  // namespace HeaderBackTapTarget
namespace haptic_feedback {
void touchAction() {}
}  // namespace haptic_feedback
namespace bleturner {
bool ready = true;
bool beforeScreenChange(int, bool) { return ready; }
}  // namespace bleturner
struct RenderLock {
  ~RenderLock() {}
  void unlock() {}
};
struct ActivityResult {};
struct Activity {
  explicit Activity(std::string n) : name(std::move(n)) {}
  virtual ~Activity() = default;
  std::string name;
  ActivityResult result;
  std::function<void(ActivityResult)> resultHandler;
  std::function<void()> onLoop, onEnterFn;
  bool exclusive = false;
  int loops = 0;
  virtual void loop() {
    ++loops;
    if (onLoop) onLoop();
  }
  virtual void onEnter() {
    if (onEnterFn) onEnterFn();
  }
  virtual void onExit() {}
  bool requiresExclusiveStorageLoop() const { return exclusive; }
  bool isReaderActivity() const { return false; }
  bool isHomeActivity() const { return false; }
  bool handleHomeGesture() { return false; }
};
struct LaterReadingActivity : Activity {
  LaterReadingActivity(GfxRenderer&, MappedInputManager&, bool) : Activity("LaterReading") {}
};
struct FrontlightPanelActivity : Activity {
  FrontlightPanelActivity(GfxRenderer&, MappedInputManager&) : Activity("FrontlightPanel") {}
};
template <class T, class... Args>
std::unique_ptr<T> makeUniqueNoThrow(Args&&... args) {
  return std::make_unique<T>(std::forward<Args>(args)...);
}
enum class HomeMenuItem { NONE };
struct ActivityManager {
  enum class PendingAction { None, Pop, Push, Replace, ReplaceForSleep };
  GfxRenderer& renderer;
  MappedInputManager& mappedInput;
  std::unique_ptr<Activity> currentActivity, pendingActivity;
  std::vector<std::unique_ptr<Activity>> stackActivities;
  PendingAction pendingAction = PendingAction::None;
  bool retryLaterPending = false, retryLaterNeedsDisplay = false, retryLaterReaderFailure = false;
  bool pendingLaterAfterExit = false, pendingLaterReaderFailure = false;
  std::string retryLaterArticleId, pendingLaterArticleId;
  std::atomic<bool> requestedUpdate{false}, laterActivityEntering{false};
  void* renderTaskHandle = nullptr;
  unsigned screenVisit = 0;
  ActivityManager(GfxRenderer& r, MappedInputManager& i) : renderer(r), mappedInput(i) {}
  void loop();
  bool allowsX3HomeGesture() const;
  void replaceActivity(std::unique_ptr<Activity>&&);
  void pushActivity(std::unique_ptr<Activity>&&);
  void popActivity();
  void exitActivity(const RenderLock&) {
    if (currentActivity) currentActivity->onExit();
    currentActivity.reset();
    HeaderBackTapTarget::clear();
  }
  bool goToLaterReading(std::string_view, bool, bool) { return true; }
  void deferLaterRetry(std::string_view, bool) {}
  void goHome(HomeMenuItem = HomeMenuItem::NONE, bool = false) {}
  void requestUpdate() { requestedUpdate = true; }
};
struct CatalogActivity {
  MappedInputManager& mappedInput;
  bool cancelDownload = false, goHomeAfterCancel = false;
  void routeTouch(MappedInputManager&) {}
  bool pollDownloadInput();
};
HalGPIO gpio;
#include "methods.inc"

using B = MappedInputManager::Button;
struct Fixture {
  GfxRenderer renderer;
  MappedInputManager input{gpio, renderer};
  ActivityManager manager{renderer, input};
  Fixture() {
    gpio = HalGPIO{};
    settings = CrossPointSettings{};
    fakeMillis = 0;
    manager.currentActivity = std::make_unique<Activity>("Reader");
  }
  void frame(unsigned long time, bool down, bool deferred = false) {
    fakeMillis = time;
    gpio.down[HalGPIO::BTN_BACK] = down;
    input.setX3HomeGestureEnabled(manager.allowsX3HomeGesture());
    input.update(deferred);
  }
};

void replay_and_ack() {
  Fixture f;
  int press = 0, release = 0;
  f.manager.currentActivity->onLoop = [&] {
    press += f.input.wasPressed(B::Back);
    release += f.input.wasReleased(B::Back);
  };
  f.frame(100, true);
  f.frame(200, false);
  auto token = f.input.x3HomeReplayToken();
  assert(token);
  f.frame(201, false, true);
  f.frame(202, false);
  assert(f.input.x3HomeReplayToken() == token);
  f.manager.loop();
  assert(press == 1 && release == 0);
  assert(f.input.x3HomeReplayToken() && f.input.x3HomeReplayToken() != token);
  f.frame(203, false);
  f.manager.loop();
  assert(press == 1 && release == 1);
  assert(!f.input.x3HomeReplayToken());
}
void nested_token() {
  Fixture f;
  f.frame(100, true);
  f.frame(200, false);
  auto old = f.input.x3HomeReplayToken();
  f.manager.currentActivity->onLoop = [&] { f.input.acknowledgeX3HomeReplay(old); };
  f.manager.loop();
  assert(f.input.wasReleased(B::Back));
  assert(f.input.x3HomeReplayToken() != old);
}
void transitions() {
  Fixture f;
  f.frame(100, true);
  f.frame(200, false);
  auto old = f.input.x3HomeReplayToken();
  f.manager.pushActivity(std::make_unique<Activity>("Child"));
  f.manager.loop();
  assert(f.manager.currentActivity->name == "Child");
  assert(!f.input.x3HomeReplayToken());
  f.input.acknowledgeX3HomeReplay(old);
  f.frame(300, true);
  f.manager.popActivity();
  f.manager.loop();
  f.frame(1200, true);
  f.manager.loop();
  f.frame(1201, false);
  f.manager.loop();
  assert(f.manager.currentActivity->name == "Reader");
  assert(!f.input.wasReleased(B::Back));
}
void exclusive() {
  Fixture f;
  f.manager.currentActivity->exclusive = true;
  f.manager.replaceActivity(std::make_unique<Activity>("Other"));
  f.frame(100, true);
  f.manager.loop();
  f.frame(1000, true);
  f.manager.loop();
  assert(f.manager.currentActivity->exclusive && f.manager.currentActivity->loops == 2);
  assert(f.manager.pendingAction == ActivityManager::PendingAction::Replace);
}
void blocked_return() {
  const char* names[] = {"ButtonRemap",   "CrossPointWebServer", "FontDownload",     "OpdsBookBrowser",
                         "PluginCatalog", "PluginHubInstall",    "CalibreConnect",   "KOReaderAuth",
                         "ClockSync",     "OtaUpdate",           "SdFirmwareUpdate", "Boot",
                         "Sleep"};
  for (auto name : names) {
    Fixture f;
    f.manager.currentActivity->name = name;
    assert(!f.manager.allowsX3HomeGesture());
    f.frame(100, true);
    f.frame(1000, true);
    f.manager.loop();
    assert(f.manager.currentActivity->name == name);
  }
  Fixture f;
  f.manager.currentActivity->name = "CrossPointWebServer";
  f.manager.stackActivities.push_back(std::move(f.manager.currentActivity));
  f.manager.currentActivity = std::make_unique<Activity>("Child");
  bool callback = false;
  f.manager.stackActivities.back()->resultHandler = [&](ActivityResult) {
    callback = true;
    fakeMillis = 100;
    gpio.down[HalGPIO::BTN_BACK] = true;
    f.input.update(true);
    fakeMillis = 1000;
    f.input.update(true);
    assert(!f.input.consumeX3HomeLongPress());
  };
  f.input.setX3HomeGestureEnabled(true);
  f.manager.popActivity();
  f.manager.loop();
  assert(callback);

  Fixture entering;
  entering.input.setX3HomeGestureEnabled(true);
  auto blocked = std::make_unique<Activity>("FontDownload");
  bool entered = false;
  blocked->onEnterFn = [&] {
    entered = true;
    fakeMillis = 100;
    gpio.down[HalGPIO::BTN_BACK] = true;
    entering.input.update(true);
    fakeMillis = 1000;
    entering.input.update(true);
    assert(!entering.input.consumeX3HomeLongPress());
  };
  entering.manager.pushActivity(std::move(blocked));
  entering.manager.loop();
  assert(entered);
}
void long_navigation() {
  Fixture f;
  f.frame(100, true);
  f.manager.loop();
  f.frame(900, true);
  f.manager.loop();
  assert(f.manager.pendingAction == ActivityManager::PendingAction::Replace);
  f.manager.loop();
  assert(f.manager.currentActivity->name == "LaterReading");
  f.frame(901, false);
  f.manager.loop();
  assert(!f.input.wasReleased(B::Back));
}
void transfer_input() {
  for (bool remapped : {false, true}) {
    Fixture f;
    if (remapped) {
      settings.frontButtonBack = HalGPIO::BTN_CONFIRM;
      settings.frontButtonConfirm = HalGPIO::BTN_BACK;
    }
    CatalogActivity catalog{f.input};
    f.input.beginX3TransferInput();
    fakeMillis = 100;
    gpio.down[HalGPIO::BTN_BACK] = true;
    assert(!catalog.pollDownloadInput());
    fakeMillis = 200;
    gpio.down[HalGPIO::BTN_BACK] = false;
    assert(catalog.pollDownloadInput() && !catalog.goHomeAfterCancel);
    f.input.endX3TransferInput();
    f.input.update();
    assert(!f.input.x3HomeReplayToken());
  }
  Fixture f;
  CatalogActivity catalog{f.input};
  f.input.beginX3TransferInput();
  fakeMillis = 100;
  gpio.down[HalGPIO::BTN_BACK] = true;
  assert(!catalog.pollDownloadInput());
  fakeMillis = 900;
  assert(catalog.pollDownloadInput() && catalog.goHomeAfterCancel);
  f.input.endX3TransferInput();
  fakeMillis = 901;
  gpio.down[HalGPIO::BTN_BACK] = false;
  f.input.update();
  assert(!f.input.wasReleased(B::Back) && !f.input.consumeX3HomeLongPress());
  assert(!f.input.x3HomeReplayToken());

  Fixture other;
  gpio.x3 = false;
  CatalogActivity nonX3{other.input};
  other.input.beginX3TransferInput();
  fakeMillis = 100;
  gpio.down[HalGPIO::BTN_BACK] = true;
  assert(!nonX3.pollDownloadInput());
  other.input.endX3TransferInput();
  fakeMillis = 101;
  gpio.down[HalGPIO::BTN_BACK] = false;
  other.input.update();
  assert(other.input.wasReleased(B::Back));
}
int main() {
  replay_and_ack();
  nested_token();
  transitions();
  exclusive();
  blocked_return();
  long_navigation();
  transfer_input();
  std::puts("X3 ActivityManager host integration: PASS");
}
