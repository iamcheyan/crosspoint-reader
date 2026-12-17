"""Exercise new-family conflict checks against an in-memory SD filesystem."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'src/FontInstaller.cpp').read_text()
start = source.index('FontInstaller::Error FontInstaller::createNewFamilyDir(')
end = source.index('\nbool FontInstaller::ensureFamilyDir', start)
method = source[start:end]
harness = r'''
#include <cassert>
#include <cstdio>
#include <set>
#include <string>
struct StorageMock {
  std::set<std::string> paths;
  bool exists(const char* path) { return paths.count(path); }
  bool mkdir(const char* path) { return paths.insert(path).second; }
} Storage;
struct SdCardFontRegistry {
  static constexpr const char* FONTS_DIR_HIDDEN="/.fonts";
  static constexpr const char* FONTS_DIR_VISIBLE="/fonts";
  static const char* defaultWriteRoot() { return Storage.exists("/fonts") ? "/fonts" : "/.fonts"; }
};
struct FontInstaller {
  enum class Error { OK, INVALID_FAMILY_NAME, SD_WRITE_ERROR, FAMILY_EXISTS };
  static bool isValidFamilyName(const char* name) { return name && std::string(name)=="Family"; }
  Error createNewFamilyDir(const char*, char*, size_t);
};
''' + method + r'''
int main() {
  FontInstaller installer; char path[160];
  for (auto root : {"/.fonts", "/fonts"}) {
    for (auto ext : {"", ".ttf", ".otf", ".ttc"}) {
      Storage.paths={std::string(root)+"/Family"+ext};
      auto before=Storage.paths;
      assert(installer.createNewFamilyDir("Family",path,sizeof(path))==FontInstaller::Error::FAMILY_EXISTS);
      assert(Storage.paths==before);
    }
  }
  Storage.paths.clear();
  assert(installer.createNewFamilyDir("Family",path,sizeof(path))==FontInstaller::Error::OK);
  assert(std::string(path)=="/.fonts/Family");
  assert(installer.createNewFamilyDir("Family",path,sizeof(path))==FontInstaller::Error::FAMILY_EXISTS);
  assert(installer.createNewFamilyDir("../escape",path,sizeof(path))==FontInstaller::Error::INVALID_FAMILY_NAME);
  Storage.paths.clear();
  assert(installer.createNewFamilyDir("Family",path,4)==FontInstaller::Error::INVALID_FAMILY_NAME);
  assert(Storage.paths.empty());
}
'''
with tempfile.TemporaryDirectory() as directory:
    cpp = Path(directory) / 'test.cpp'
    binary = Path(directory) / 'test'
    cpp.write_text(harness)
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-Wall', '-Wextra', '-Werror', str(cpp), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print('PASS: both roots, loose fonts, invalid names and bounded paths')

activity = (root / 'src/activities/settings/FontDownloadActivity.cpp').read_text()
transfer = activity[activity.index('void FontDownloadActivity::downloadFamily('):activity.index('void FontDownloadActivity::promptDeleteSelectedFamily(')]
assert 'fontInstaller_.deleteFamily' not in transfer
assert 'createNewFamilyDir' in transfer and 'Storage.exists(destPath) || Storage.exists(partPath)' in transfer
assert 'for (uint32_t j = 0; j < createdFiles; ++j)' in transfer
assert 'bool FontDownloadActivity::showUpdateAllRow() const { return false; }' in activity
assert 'downloadFamily(family, /*preserveExistingFiles=*/family.installed)' not in activity
print('PASS: download cleanup and update entry safeguards')
