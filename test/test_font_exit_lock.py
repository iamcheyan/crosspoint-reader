"""Run the real font activity exit under the manager's already-held render lock."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / "src/activities/settings/FontDownloadActivity.cpp").read_text()
start = source.index("void FontDownloadActivity::onExit() {")
end = source.index("\n}\n", start) + 3
method = source[start:end]
harness = r'''
#include <cassert>
#include <string>
#include <memory>
static bool lockHeld = true;
struct RenderLock {
  template<class T> RenderLock(T&) { assert(!lockHeld && "render lock recursively acquired"); lockHeld = true; }
  ~RenderLock() { lockHeld = false; }
};
struct Activity { void onExit() {} };
struct System {
  int loads = 0;
  void ensureLoaded(int&) { assert(lockHeld); ++loads; }
  void applyUiFont(int&, const char*) { assert(lockHeld); }
} sdFontSystem;
struct Settings { const char* uiFontFamilyName = ""; } SETTINGS;
constexpr int WIFI_MODE_NULL = 0;
struct Wifi { int mode = 0, disconnects = 0; int getMode() { return mode; } void disconnect(bool) { ++disconnects; } } WiFi;
void delay(int) {}
static int restarts = 0;
void silentRestart() { ++restarts; }
struct FontDownloadActivity : Activity {
  std::unique_ptr<int> preview_;
  std::string autoFamilyName_;
  bool fontsSuspended_ = false;
  int renderer = 0;
  void onExit();
};
''' + method + r'''
int main() {
  FontDownloadActivity automatic;
  automatic.autoFamilyName_ = "NotoSansSC";
  automatic.fontsSuspended_ = true;
  automatic.onExit();
  assert(sdFontSystem.loads == 1 && !automatic.fontsSuspended_ && restarts == 0);
  automatic.onExit();
  assert(sdFontSystem.loads == 1);
  FontDownloadActivity manual;
  WiFi.mode = 1;
  manual.onExit();
  assert(WiFi.disconnects == 1 && restarts == 1);
}
'''
with tempfile.TemporaryDirectory(prefix="font-exit-") as directory:
    cpp = Path(directory) / "exit.cpp"
    binary = Path(directory) / "exit"
    cpp.write_text(harness)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print("Font exit completes with manager lock held; automatic restoration and manual Wi-Fi teardown verified")
