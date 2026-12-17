#include "FontInstaller.h"

#include <HalStorage.h>
#include <Logging.h>

#include <cctype>
#include <cstring>

#include "CjkFontPolicy.h"
#include "CrossPointSettings.h"

FontInstaller::FontInstaller(const SdCardFontRegistry& registry) : registry_(registry) {}

bool FontInstaller::isValidFamilyName(const char* name) {
  if (name == nullptr || name[0] == '\0') return false;

  // Reject path traversal
  if (strstr(name, "..") != nullptr) return false;
  if (strchr(name, '/') != nullptr) return false;
  if (strchr(name, '\\') != nullptr) return false;

  for (const char* p = name; *p != '\0'; ++p) {
    char c = *p;
    if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_') {
      return false;
    }
  }
  return true;
}

// Shared filename validation: rejects path separators / traversal, requires
// the given extension (case-insensitive), and restricts the basename to
// alphanumeric + hyphen + underscore. No additional dots — keeps stray
// "Foo.cpfont.tmp"-style names out. Anything that could escape the family
// directory or refer to a different one is a hard reject.
static bool isValidFontFilenameWithExt(const char* name, const char* ext) {
  if (name == nullptr || name[0] == '\0') return false;

  if (strstr(name, "..") != nullptr) return false;
  if (strchr(name, '/') != nullptr) return false;
  if (strchr(name, '\\') != nullptr) return false;

  const size_t extLen = strlen(ext);
  const size_t nameLen = strlen(name);
  if (nameLen <= extLen) return false;
  if (strcasecmp(name + nameLen - extLen, ext) != 0) return false;

  const size_t baseLen = nameLen - extLen;
  for (size_t i = 0; i < baseLen; ++i) {
    char c = name[i];
    if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_') {
      return false;
    }
  }
  return true;
}

bool FontInstaller::isValidCpfontFilename(const char* name) { return isValidFontFilenameWithExt(name, ".cpfont"); }

bool FontInstaller::isValidVectorFontFilename(const char* name) {
  return isValidFontFilenameWithExt(name, ".ttf") || isValidFontFilenameWithExt(name, ".otf");
}

FontInstaller::Error FontInstaller::createNewFamilyDir(const char* familyName, char* dirPath, size_t dirPathSize) {
  if (!isValidFamilyName(familyName)) return Error::INVALID_FAMILY_NAME;
  const char* roots[] = {SdCardFontRegistry::FONTS_DIR_HIDDEN, SdCardFontRegistry::FONTS_DIR_VISIBLE};
  const char* extensions[] = {"", ".ttf", ".otf", ".ttc"};
  for (const char* root : roots) {
    for (const char* ext : extensions) {
      char path[160];
      if (snprintf(path, sizeof(path), "%s/%s%s", root, familyName, ext) >= static_cast<int>(sizeof(path)))
        return Error::INVALID_FAMILY_NAME;
      if (Storage.exists(path)) return Error::FAMILY_EXISTS;
    }
  }
  const char* root = SdCardFontRegistry::defaultWriteRoot();
  if (snprintf(dirPath, dirPathSize, "%s/%s", root, familyName) >= static_cast<int>(dirPathSize))
    return Error::INVALID_FAMILY_NAME;
  if (!Storage.exists(root) && !Storage.mkdir(root)) return Error::SD_WRITE_ERROR;
  // Do not reuse a directory that appeared after the initial check.
  if (Storage.exists(dirPath)) return Error::FAMILY_EXISTS;
  return Storage.mkdir(dirPath) ? Error::OK : Error::SD_WRITE_ERROR;
}

bool FontInstaller::ensureFamilyDir(const char* familyName) {
  // Reuse the family's existing root if installed; otherwise pick the
  // default-write root (hidden if no roots exist yet).
  const char* root = SdCardFontRegistry::findFamilyRoot(familyName);
  if (!root) root = SdCardFontRegistry::defaultWriteRoot();

  if (!Storage.exists(root)) {
    if (!Storage.mkdir(root)) {
      LOG_ERR("FONT", "Failed to create fonts dir: %s", root);
      return false;
    }
  }

  char dirPath[160];
  snprintf(dirPath, sizeof(dirPath), "%s/%s", root, familyName);

  if (!Storage.exists(dirPath)) {
    if (!Storage.mkdir(dirPath)) {
      LOG_ERR("FONT", "Failed to create family dir: %s", dirPath);
      return false;
    }
  }
  return true;
}

bool FontInstaller::validateCpfontFile(const char* path) {
  HalFile file;
  if (!Storage.openFileForRead("FONT", path, file)) {
    LOG_ERR("FONT", "Cannot open for validation: %s", path);
    return false;
  }

  uint8_t magic[CPFONT_MAGIC_LEN];
  size_t bytesRead = file.read(magic, CPFONT_MAGIC_LEN);
  file.close();

  if (bytesRead < CPFONT_MAGIC_LEN) {
    LOG_ERR("FONT", "File too small: %s (%zu bytes)", path, bytesRead);
    return false;
  }

  if (memcmp(magic, "CPFONT\0\0", CPFONT_MAGIC_LEN) != 0) {
    LOG_ERR("FONT", "Bad magic in: %s", path);
    return false;
  }

  return true;
}

void FontInstaller::buildFontPath(const char* family, const char* filename, char* outBuf, size_t outBufSize) {
  // Use the same root selection as ensureFamilyDir: existing install dir wins,
  // otherwise the default-write root.
  const char* root = SdCardFontRegistry::findFamilyRoot(family);
  if (!root) root = SdCardFontRegistry::defaultWriteRoot();
  snprintf(outBuf, outBufSize, "%s/%s/%s", root, family, filename);
}

FontInstaller::Error FontInstaller::deleteFamily(const char* familyName, const bool userRequested) {
  if (!isValidFamilyName(familyName)) {
    return Error::INVALID_FAMILY_NAME;
  }

  // A family may exist in either root (or, edge case, both). Remove from both.
  const char* roots[] = {SdCardFontRegistry::FONTS_DIR_HIDDEN, SdCardFontRegistry::FONTS_DIR_VISIBLE};
  bool removedAny = false;
  bool sawAny = false;
  for (const char* root : roots) {
    char dirPath[160];
    snprintf(dirPath, sizeof(dirPath), "%s/%s", root, familyName);
    if (!Storage.exists(dirPath)) continue;
    sawAny = true;
    if (!Storage.removeDir(dirPath)) {
      LOG_ERR("FONT", "Failed to remove family dir: %s", dirPath);
      return Error::SD_WRITE_ERROR;
    }
    removedAny = true;
  }

  if (!sawAny) {
    LOG_DBG("FONT", "Family not found in any fonts root: %s", familyName);
    return Error::OK;  // Already gone
  }
  (void)removedAny;

  const bool wasSelected = strcmp(SETTINGS.sdFontFamilyName, familyName) == 0;
  if (userRequested) {
    SETTINGS.cjkAutoFontSuppressed |= cjk_font_policy::suppressionBit(familyName);
    if (wasSelected) SETTINGS.readerFontExplicit = true;
  }

  // Persist fallback and suppression together, after successful removal.
  if (wasSelected) {
    SETTINGS.clearSdFontFamily();
    LOG_DBG("FONT", "Cleared active SD font (deleted family: %s)", familyName);
  } else if (userRequested) {
    SETTINGS.saveToFile();
  }

  return Error::OK;
}

bool FontInstaller::isFamilyInstalled(const char* familyName) const {
  return registry_.findFamily(familyName) != nullptr;
}
