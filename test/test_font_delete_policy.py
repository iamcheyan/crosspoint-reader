"""Exercise production deleteFamily with fake SD storage and persisted settings."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'src/FontInstaller.cpp').read_text()
start = source.index('FontInstaller::Error FontInstaller::deleteFamily(')
end = source.index('\nbool FontInstaller::isFamilyInstalled', start)
body = source[start:end]
code = r'''
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include "CjkFontPolicy.h"
#define LOG_ERR(...) ((void)0)
#define LOG_DBG(...) ((void)0)
struct Settings {
  char sdFontFamilyName[32] = "NotoSansSC";
  bool readerFontExplicit = false;
  uint8_t cjkAutoFontSuppressed = 0;
  int saves = 0;
  void saveToFile() { ++saves; }
  void clearSdFontFamily() { sdFontFamilyName[0] = 0; saveToFile(); }
} SETTINGS;
struct Store {
  bool present = true, fail = false;
  bool exists(const char* path) { return present && std::strstr(path, "/.fonts/"); }
  bool removeDir(const char*) { if (fail) return false; present = false; return true; }
} Storage;
struct SdCardFontRegistry {
  static constexpr const char* FONTS_DIR_HIDDEN = "/.fonts";
  static constexpr const char* FONTS_DIR_VISIBLE = "/fonts";
};
struct FontInstaller {
  enum class Error { OK, INVALID_FAMILY_NAME, SD_WRITE_ERROR };
  static bool isValidFamilyName(const char* s) { return s && *s && !std::strchr(s, '/'); }
  Error deleteFamily(const char*, bool);
};
''' + body + r'''
int main() {
  FontInstaller installer;
  Storage.fail = true;
  assert(installer.deleteFamily("NotoSansSC", true) == FontInstaller::Error::SD_WRITE_ERROR);
  assert(SETTINGS.saves == 0 && SETTINGS.cjkAutoFontSuppressed == 0 && !SETTINGS.readerFontExplicit);
  Storage.fail = false;
  assert(installer.deleteFamily("NotoSansSC", true) == FontInstaller::Error::OK);
  assert(SETTINGS.saves == 1 && SETTINGS.cjkAutoFontSuppressed == 1 && SETTINGS.readerFontExplicit);
  assert(SETTINGS.sdFontFamilyName[0] == 0);
  Storage.present = true;
  assert(installer.deleteFamily("NotoSansJP", true) == FontInstaller::Error::OK);
  assert(SETTINGS.saves == 2 && SETTINGS.cjkAutoFontSuppressed == 3);
  Storage.present = true;
  SETTINGS.cjkAutoFontSuppressed = 0;
  assert(installer.deleteFamily("NotoSansSC", false) == FontInstaller::Error::OK);
  assert(SETTINGS.cjkAutoFontSuppressed == 0);
}
'''
with tempfile.TemporaryDirectory(prefix='font-delete-') as tmp:
    cpp, exe = Path(tmp) / 'test.cpp', Path(tmp) / 'test'
    cpp.write_text(code)
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-Wall', '-Wextra', '-Werror', '-I', str(root / 'src'), str(cpp), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print('PASS: user deletion, independent suppression, active fallback, failure and automatic cleanup')
