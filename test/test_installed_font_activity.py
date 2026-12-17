"""Host-check installed-font deletion against the production activity method."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'src/activities/settings/InstalledFontActivity.cpp').read_text()
start = source.index('void InstalledFontActivity::deleteSelected()')
body = source[start:]
assert body.count('{') == body.count('}')
code = r'''
#include <cassert>
#include <cstring>
struct Family { bool loose = false; };
struct Registry {
  Family family;
  bool found = true;
  const Family* findFamily(const char*) { return found ? &family : nullptr; }
};
struct System {
  Registry r;
  int released = 0, scanned = 0, loaded = 0;
  Registry& registry() { return r; }
  void releaseForStorage(int&) { ++released; }
  void refreshRegistry() { ++scanned; }
  void ensureLoaded(int&) { ++loaded; }
  void applyUiFont(int&, const char*) {}
} sdFontSystem;
struct Settings { const char* uiFontFamilyName = ""; } SETTINGS;
struct FontInstaller {
  enum class Error { OK, FAILED };
  Error result = Error::OK;
  int calls = 0;
  bool requested = false;
  static bool isValidFamilyName(const char* name) { return std::strcmp(name, "bad/name") != 0; }
  Error deleteFamily(const char*, bool user) { ++calls; requested = user; return result; }
};
struct RenderLock { template<class T> explicit RenderLock(T&) {} };
#define STR_DONE 1
#define STR_ERROR_GENERAL_FAILURE 2
const char* tr(int) { return ""; }
struct Popup { int errors = 0; void showMessage(const char*, const char*, const char**, int, int, decltype(nullptr)) { ++errors; } };
struct InstalledFontActivity {
  char selectedName_[128] = "NotoSansSC";
  int renderer = 0;
  FontInstaller installer_;
  Popup actions_;
  void deleteSelected();
};
''' + body + r'''
int main() {
  InstalledFontActivity a;
  sdFontSystem.r.found = false; a.deleteSelected(); assert(!a.installer_.calls);
  sdFontSystem.r.found = true; sdFontSystem.r.family.loose = true;
  a.deleteSelected(); assert(!a.installer_.calls);
  sdFontSystem.r.family.loose = false;
  std::strcpy(a.selectedName_, "bad/name"); a.deleteSelected(); assert(!a.installer_.calls);
  std::strcpy(a.selectedName_, "NotoSansSC"); a.deleteSelected();
  assert(a.installer_.calls == 1 && a.installer_.requested);
  assert(sdFontSystem.released == 1 && sdFontSystem.scanned == 1 && sdFontSystem.loaded == 1);
  a.installer_.result = FontInstaller::Error::FAILED; a.deleteSelected();
  assert(a.actions_.errors == 1 && sdFontSystem.loaded == 2 && sdFontSystem.scanned == 2);
}
'''
with tempfile.TemporaryDirectory(prefix='installed-font-') as tmp:
    cpp, exe = Path(tmp) / 'test.cpp', Path(tmp) / 'test'
    cpp.write_text(code)
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-Wall', '-Wextra', '-Werror', str(cpp), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
assert 'if (!result.isCancelled) deleteSelected();' in source
assert 'WiFi' not in source
print('PASS: offline confirmed deletion, user-request flag, safety guards and restoration on failure')
