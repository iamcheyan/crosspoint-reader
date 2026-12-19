#!/usr/bin/env python3
"""Regression checks for font catalog error transitions and repaint ordering."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'src/activities/settings/FontDownloadActivity.cpp').read_text()

def method(signature):
    start = source.index(signature)
    opening = source.index('{', start)
    depth, pos = 1, opening + 1
    while depth:
        depth += (source[pos] == '{') - (source[pos] == '}')
        pos += 1
    return source[start:pos]

auto = method('void FontDownloadActivity::onWifiSelectionComplete(')
# Every error publication in the synchronous callback schedules a repaint only
# after its lock scope ends, including errors after partially clearing a catalog.
assert auto.count('state_ = ERROR;') == 4
for part in auto.split('state_ = ERROR;')[1:]:
    assert part.index('}') < part.index('requestUpdate();') < part.index('return;')
assert auto.index('clearManifest();') < auto.index('state_ = ERROR;')
assert auto.index('manifestAvailable_ = true;') > auto.index('if (!fetchAndParseManifest())')
assert 'requestUpdateAndWait();' not in auto[auto.index('if (!fetchAndParseManifest())'):]

handler = method('bool FontDownloadActivity::handleCustomInput()')
harness = r'''
#include <cassert>
#include <string>
struct Input {
  enum class Button { Back, Confirm };
  bool back = false, confirm = false, tap = false;
  bool wasReleased(Button b) { return b == Button::Back ? back : confirm; }
  bool wasScreenTapped(int&, int&) { return tap; }
};
using MappedInputManager = Input;
struct Popup { template<class F> bool handleInput(Input&, F) { return false; } };
struct WiFiStub { int status() { return 0; } } WiFi;
constexpr int WL_CONNECTED = 1;
struct FontDownloadActivity {
  enum State { GROUP_LIST, FAMILY_LIST, COMPLETE, ERROR } state_ = ERROR;
  struct RenderLock { RenderLock(FontDownloadActivity&) {} };
  Popup fontActions_; Input mappedInput;
  bool autoStartPending_ = false, manifestAvailable_ = false;
  int pendingUseFamily_ = -1, updates = 0, clears = 0, finishes = 0;
  std::string autoFamilyName_;
  void requestUpdate() { ++updates; }
  void onWifiSelectionComplete(bool) {}
  bool handlePreview() { return false; }
  void useFamily(int) {}
  void clearManifest() { ++clears; }
  void finish() { ++finishes; }
  bool handleCustomInput();
};
''' + handler + r'''
int main() {
  for (int mode = 0; mode < 3; ++mode) {
    for (int action = 0; action < 3; ++action) {
      FontDownloadActivity f;
      f.autoFamilyName_ = mode == 0 ? "auto" : "";
      f.manifestAvailable_ = mode == 2;
      f.mappedInput.back = action == 0;
      f.mappedInput.confirm = action == 1;
      f.mappedInput.tap = action == 2;
      assert(f.handleCustomInput());
      if (mode != 2) {
        assert(f.finishes == 1 && f.clears == 1 && f.state_ == f.ERROR);
      } else {
        assert(f.finishes == 0 && f.clears == 0 && f.state_ == f.FAMILY_LIST && f.updates == 1);
      }
    }
  }
}
'''
with tempfile.TemporaryDirectory(prefix='font-errors-') as tmp:
    path = Path(tmp)
    (path / 'test.cpp').write_text(harness)
    subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', str(path / 'test.cpp'), '-o', str(path / 'test')], check=True)
    subprocess.run([str(path / 'test')], check=True)
print('Font error transitions: PASS')
