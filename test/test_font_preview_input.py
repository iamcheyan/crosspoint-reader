"""Preview downloads must not swallow remapped navigation or touch input."""
from pathlib import Path
import os
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[1]
header = (ROOT / 'src/activities/settings/FontDownloadActivity.h').read_text()
assert 'static constexpr const char* previewPath_ = "/.crosspoint/font-preview.bmp";' in header, \
    'Preview cache must use one bounded replaceable file, not accumulate per-family images'
source=(ROOT/'src/activities/settings/FontDownloadActivity.cpp').read_text()
start=source.index('bool FontDownloadActivity::handlePreview()')
opening=source.index('{',start);depth=0
for end in range(opening,len(source)):
    if source[end]=='{':depth+=1
    elif source[end]=='}':
        depth-=1
        if depth==0:break
method=source[start:end+1]
harness=r'''
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
unsigned long millis() { return 2000; }
struct RenderLock { template<class T> explicit RenderLock(T&) {} };
struct MappedInputManager {
  enum class Button { Up,Down,NavNext,NavPrevious,Back,Confirm };
  Button active=Button::Up;
  bool held=false,press=false,release=false,touch=false;
  bool isPressed(Button b) const { return held && b==active; }
  bool wasPressed(Button b) const { return press && b==active; }
  bool wasReleased(Button b) const { return release && b==active; }
  bool wasScreenTapped(int&,int&) const { return touch; }
  bool isScreenTouchHeld(int&,int&) const { return touch; }
  bool wasScreenTouchReleased() const { return touch; }
};
struct FontDownloadActivity {
  enum { FAMILY_LIST, GROUP_LIST };
  enum class PreviewStatus { Idle,Waiting,Loading,Ready,Unavailable };
  struct Family { std::string name; struct { int name=1; } preview; };
  std::vector<Family> families_{{"TestFont",{1}}};
  int state_=FAMILY_LIST,previewFamily_=0,loads=0;
  bool preview_=true;
  unsigned long previewChangedMs_=0;
  char previewPath_[128]{};
  PreviewStatus previewStatus_=PreviewStatus::Waiting;
  struct { int selected=0; } nav;
  MappedInputManager mappedInput;
  int familyIndexFromList(int x) { return x; }
  const char* str(const std::string& x) { return x.c_str(); }
  void requestUpdate() {}
  void loadPreview() { ++loads; }
  bool handlePreview();
};
'''+method+r'''
int main() {
  for (auto button:{MappedInputManager::Button::NavNext,MappedInputManager::Button::NavPrevious,
                   MappedInputManager::Button::Back,MappedInputManager::Button::Confirm}) {
    FontDownloadActivity activity;
    activity.mappedInput.active=button;
    activity.mappedInput.held=true;
    assert(!activity.handlePreview() && activity.loads==0);
    activity.mappedInput.held=false;activity.mappedInput.press=true;
    assert(!activity.handlePreview() && activity.loads==0);
    activity.mappedInput.press=false;activity.mappedInput.release=true;
    assert(!activity.handlePreview() && activity.loads==0);
  }
  FontDownloadActivity touch;
  touch.mappedInput.touch=true;
  assert(!touch.handlePreview() && touch.loads==0);
  touch.mappedInput.touch=false;
  assert(touch.handlePreview() && touch.loads==1);
}
'''
with tempfile.TemporaryDirectory(prefix='font-preview-input-') as directory:
    cpp=Path(directory)/'input.cpp';binary=Path(directory)/'input';cpp.write_text(harness)
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++20','-Wall','-Wextra','-Werror',str(cpp),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
print('PASS: preview requests yield to navigation holds/edges, confirm/back and touch')
