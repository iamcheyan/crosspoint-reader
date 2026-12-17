"""Exercise font-library routing using production methods and small host stubs."""
from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
LIBRARY = ROOT / "src/activities/settings/FontLibraryActivity.cpp"
assert LIBRARY.exists(), "Settings needs a font library with all three language categories"
source = LIBRARY.read_text()


def method(text, signature):
    start = text.index(signature)
    opening = text.index("{", start)
    depth = 0
    for end in range(opening, len(text)):
        if text[end] == "{":
            depth += 1
        elif text[end] == "}":
            depth -= 1
            if depth == 0:
                return text[start:end + 1] + "\n"
    raise AssertionError("unterminated production method: " + signature)



harness = r"""
#include <cassert>
#include <functional>
#include <memory>
#include <string>
#include <utility>
struct ActivityResult {};
struct Base { virtual ~Base() = default; };
struct Render {};
struct Input {};
struct Registry {};
struct System { Registry r; const Registry& registry() { return r; } } sdFontSystem;
struct FontDownloadActivity : Base {
  std::string script;
  FontDownloadActivity(Render&, Input&, const char*, const char* group) : script(group ? group : "") {}
};
struct InstalledFontActivity : Base {
  InstalledFontActivity(Render&, Input&) {}
};
template<class T, class... Args> std::unique_ptr<T> makeUniqueNoThrow(Args&&... args) {
  return std::make_unique<T>(std::forward<Args>(args)...);
}
#define LOG_ERR(...) ((void)0)
struct FontLibraryActivity {
  enum class Row { Chinese, English, Japanese, Installed, All, Count };
  Render renderer;
  Input mappedInput;
  struct App { void clearTapFlash() {} } app;
  std::unique_ptr<Base> child;
  int repaints = 0;
  void requestUpdate() { repaints++; }
  template<class T, class Callback> void startActivityForResult(std::unique_ptr<T> p, Callback) { child=std::move(p); }
  int listCount() const;
  void activateIndex(int);
  void openCatalog(const char*);
};
"""
harness += method(source, "int FontLibraryActivity::listCount() const")
harness += method(source, "void FontLibraryActivity::activateIndex(const int index)")
harness += method(source, "void FontLibraryActivity::openCatalog(const char* scriptTag)")
harness += r"""
int main() {
  FontLibraryActivity library;
  assert(library.listCount() == 5);
  const char* groups[] = {"chinese", "latin", "japanese"};
  for (int i=0;i<3;i++) {
    library.activateIndex(i);
    auto* catalog=dynamic_cast<FontDownloadActivity*>(library.child.get());
    assert(catalog && catalog->script == groups[i]);
  }
  library.activateIndex(3);
  assert(dynamic_cast<InstalledFontActivity*>(library.child.get()));
  library.activateIndex(4);
  assert(dynamic_cast<FontDownloadActivity*>(library.child.get())->script.empty());
  library.child.reset();
  library.activateIndex(-1);
  assert(!library.child);
  library.activateIndex(5);
  assert(!library.child);
}
"""
with tempfile.TemporaryDirectory(prefix="font-library-test-") as tmp:
    cpp = Path(tmp) / "routing.cpp"
    binary = Path(tmp) / "routing"
    cpp.write_text(harness)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print("PASS: Chinese/English/Japanese always available; installed-font route needs no network; invalid rows ignored")

catalog = (ROOT / "src/activities/settings/FontDownloadActivity.cpp").read_text()
assert "void FontDownloadActivity::openInitialGroup()" in catalog, "A chosen language must open its own catalog, never the unfiltered list"
filter_harness = r"""
#include <cassert>
#include <string>
#include <vector>
struct RenderLock { template<class T> explicit RenderLock(T&) {} };
struct FontDownloadActivity {
  enum State { GROUP_LIST, FAMILY_LIST };
  State state_ = GROUP_LIST;
  std::string initialScriptTag_;
  int initialScriptGroup_ = -1;
  bool groups = true;
  std::vector<int> filteredIndices_;
  bool rowsDirty_ = false;
  struct Nav { void reset() {} } nav, groupNav_;
  bool hasGroupScreen() const { return groups && initialScriptTag_.empty(); }
  void buildFilteredIndices(int index) { filteredIndices_ = {index}; }
  void enterGroup(int index) { buildFilteredIndices(index); state_=FAMILY_LIST; }
  void openInitialGroup();
};
""" + method(catalog, "void FontDownloadActivity::openInitialGroup()") + r"""
int main() {
  FontDownloadActivity a;
  a.openInitialGroup();
  assert(a.state_==FontDownloadActivity::GROUP_LIST);
  a.initialScriptTag_="japanese";
  a.initialScriptGroup_=18;
  a.openInitialGroup();
  assert(a.state_==FontDownloadActivity::FAMILY_LIST && a.filteredIndices_==std::vector<int>{19});
  a.initialScriptGroup_=-1;
  a.openInitialGroup();
  assert(a.state_==FontDownloadActivity::FAMILY_LIST && a.filteredIndices_.empty());
  a.initialScriptTag_.clear(); a.groups=false;
  a.openInitialGroup();
  assert(a.state_==FontDownloadActivity::FAMILY_LIST && a.filteredIndices_==std::vector<int>{0});
}
"""
with tempfile.TemporaryDirectory(prefix="font-filter-test-") as tmp:
    cpp = Path(tmp) / "filter.cpp"
    binary = Path(tmp) / "filter"
    cpp.write_text(filter_harness)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print("PASS: requested catalog group, missing group and legacy ungrouped catalogs")

settings = (ROOT / "src/CrossPointSettings.cpp").read_text()
assert 'doc["readerFontExplicit"] = readerFontExplicit;' in settings, "Explicit font choices must survive restart"
assert 'readerFontExplicit = doc["readerFontExplicit"] | (sfn[0] != \'\\0\');' in settings, "Legacy saved font choices must be preserved"
for path in ("src/activities/settings/LanguageSelectActivity.cpp", "src/activities/network/WifiSelectionActivity.cpp"):
    text = (ROOT / path).read_text()
    assert "canSelectReaderFamily(SETTINGS.sdFontFamilyName, SETTINGS.readerFontExplicit)" in text, path
print("PASS: persistent explicit selection fences automatic language and Wi-Fi font selection")

assert "void FontDownloadActivity::useFamily(" in catalog, "Installed catalog fonts need a Use action, not only Delete"
use_harness = r"""
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
struct RenderLock { template<class T> explicit RenderLock(T&) {} };
#define LOG_ERR(...) ((void)0)
struct Settings {
  char sdFontFamilyName[32] = "NotoSansSC";
  bool readerFontExplicit = false;
  int saves = 0;
  void saveToFile() { ++saves; }
} SETTINGS;
struct FontInstaller { static bool isValidFamilyName(const char* s) { return *s && !std::strchr(s,'/'); } };
struct FontDownloadActivity {
  struct Family { std::string name; bool installed; };
  std::vector<Family> families_{{"NotoSansJP",true},{"Missing",false},{"../bad",true},{std::string(40,'a'),true}};
  const char* str(const std::string& s) { return s.c_str(); }
  bool finished = false;
  void finish() { finished = true; }
  void useFamily(int);
};
""" + method(catalog, "void FontDownloadActivity::useFamily(const int familyIndex)") + r"""
int main() {
  FontDownloadActivity a;
  for (int i : {-1,1,2,3,4}) { a.useFamily(i); assert(SETTINGS.saves==0 && !a.finished); }
  a.useFamily(0);
  assert(std::string(SETTINGS.sdFontFamilyName)=="NotoSansJP");
  assert(SETTINGS.readerFontExplicit && SETTINGS.saves==1 && a.finished);
}
"""
with tempfile.TemporaryDirectory(prefix="font-use-test-") as tmp:
    cpp = Path(tmp) / "use.cpp"
    binary = Path(tmp) / "use"
    cpp.write_text(use_harness)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print("PASS: use installed font persists explicit choice; invalid and unavailable names do not change settings")

text_settings = (ROOT / "src/activities/settings/TextSettingsActivity.cpp").read_text()
selection_harness = r"""
#include <cassert>
#include <vector>
struct Settings {
  char sdFontFamilyName[32] = {};
  bool readerFontExplicit = false;
  int saves = 0;
  void saveToFile() { ++saves; }
} SETTINGS;
struct TextSettingsActivity {
  enum class Tab { Family, Size, Layout, Style };
  struct Font { bool isBuiltin; };
  Tab tab_ = Tab::Family;
  std::vector<Font> fonts_{{true},{false}};
  int currentFamilyIndex_ = 0, currentSizeIndex_ = 0;
  int switches = 0, repaints = 0;
  void applyFamily(int row) { ++switches; currentFamilyIndex_=row; SETTINGS.readerFontExplicit=true; }
  void applySize(int row) { currentSizeIndex_=row; }
  void confirmLayoutRow(int) {}
  void confirmStyleRow(int) {}
  void requestUpdate() { ++repaints; }
  void activateRow(int);
};
""" + method(text_settings, "void TextSettingsActivity::activateRow(int row)") + r"""
int main() {
  TextSettingsActivity activity;
  activity.activateRow(0);
  assert(SETTINGS.readerFontExplicit && SETTINGS.saves==1);
  activity.activateRow(0);
  assert(SETTINGS.saves==1);
  SETTINGS.readerFontExplicit=false;
  activity.currentFamilyIndex_=1;
  activity.activateRow(1);
  assert(SETTINGS.readerFontExplicit && SETTINGS.saves==2);
}
"""
with tempfile.TemporaryDirectory(prefix="font-explicit-test-") as tmp:
    cpp = Path(tmp) / "selection.cpp"
    binary = Path(tmp) / "selection"
    cpp.write_text(selection_harness)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print("PASS: confirming the active built-in or SD font persists the manual choice")

signature = "bool acceptsCatalogFamily(JsonObjectConst family, const std::string& requestedFamily,"
assert signature in catalog, "The expanded catalog must filter before allocating family/file tables"
selection = method(catalog, signature)
filtering_harness = r"""
#include <cassert>
#include <cstring>
#include <string>
#include <vector>
struct JsonVariantConst {
  const char* value;
  template<class T> T as() const { return value; }
};
using JsonArrayConst = std::vector<JsonVariantConst>;
struct JsonObjectConst {
  const char* name;
  JsonArrayConst scripts;
  struct Value {
    const JsonObjectConst* owner;
    const char* operator|(const char*) const { return owner->name; }
    template<class T> T as() const { return owner->scripts; }
  };
  Value operator[](const char*) const { return Value{this}; }
};
""" + selection + r"""
int main() {
  JsonObjectConst font{"NotoSansJP",{{"japanese"},{"latin"}}};
  assert(acceptsCatalogFamily(font,"",""));
  assert(acceptsCatalogFamily(font,"","japanese"));
  assert(acceptsCatalogFamily(font,"","latin"));
  assert(!acceptsCatalogFamily(font,"","chinese"));
  assert(acceptsCatalogFamily(font,"NotoSansJP","chinese"));
  assert(!acceptsCatalogFamily(font,"NotoSansSC",""));
  font.scripts.clear();
  assert(!acceptsCatalogFamily(font,"","japanese"));
}
"""
with tempfile.TemporaryDirectory(prefix="font-catalog-filter-") as tmp:
    cpp = Path(tmp) / "filter.cpp"
    binary = Path(tmp) / "filter"
    cpp.write_text(filtering_harness)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
assert catalog.count("if (!acceptsCatalogFamily(fObj, autoFamilyName_, initialScriptTag_)) continue;") == 2
print("PASS: both catalog passes retain only the requested family/language; all-fonts mode remains available")
