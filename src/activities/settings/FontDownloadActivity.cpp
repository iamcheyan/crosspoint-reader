#include "FontDownloadActivity.h"

#include <ArduinoJson.h>
#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <HalMemory.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>
#include <esp_rom_crc.h>
#include <strings.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "CjkFontPolicy.h"
#include "CrossPointSettings.h"
#include "FontManifestReader.h"
#include "MappedInputManager.h"
#include "SdCardFontSystem.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/util/ConfirmationActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "network/HttpDownloader.h"

namespace fui = freeink::ui;

namespace {
constexpr size_t MAX_MANIFEST_BYTES = 192 * 1024;
constexpr size_t MAX_CATALOG_STRINGS = 40 * 1024;
constexpr size_t MAX_CATALOG_FILES = 768;
constexpr size_t MAX_CATALOG_FAMILIES = 128;

bool addCatalogBytes(size_t& used, const size_t extra, const size_t limit) {
  if (used > limit || extra > limit - used) return false;
  used += extra;
  return true;
}

bool isCatalogLicense(const char* family, const char* filename) {
  const size_t length = std::strlen(family);
  return std::strncmp(family, filename, length) == 0 && std::strcmp(filename + length, "-LICENSE.txt") == 0;
}

bool acceptsCatalogFamily(JsonObjectConst family, const std::string& requestedFamily,
                          const std::string& requestedScript) {
  if (!requestedFamily.empty()) return requestedFamily == (family["name"] | "");
  if (requestedScript.empty()) return true;
  for (JsonVariantConst script : family["scripts"].as<JsonArrayConst>()) {
    const char* tag = script.as<const char*>();
    if (tag && requestedScript == tag) return true;
  }
  return false;
}
}  // namespace

FontDownloadActivity::FontDownloadActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                           const char* autoFamilyName, const char* initialScriptTag)
    : UiListActivity("FontDownload", renderer, mappedInput),
      fontInstaller_(sdFontSystem.registry()),
      autoFamilyName_(autoFamilyName ? autoFamilyName : ""),
      initialScriptTag_(initialScriptTag ? initialScriptTag : "") {}

void FontDownloadActivity::activateIndex(const int index) {
  if (fontActions_.isActive()) return;
  switch (state_) {
    case GROUP_LIST:
      app.clearTapFlash();
      enterGroup(index);
      requestUpdate();
      return;
    case FAMILY_LIST:
      nav.selected = index;
      // Activation starts a download or opens the delete prompt; a lingering
      // flash would gray an unrelated row.
      app.clearTapFlash();
      activateSelected();  // ends with requestUpdateAndWait itself
      return;
    case WIFI_SELECTION:
    case LOADING_MANIFEST:
    case DOWNLOADING:
    case COMPLETE:
    case ERROR:
      return;
  }
}

fui::ListNav& FontDownloadActivity::activeNav() { return state_ == GROUP_LIST ? groupNav_ : nav; }

void FontDownloadActivity::onBackButton() {
  if (state_ != FAMILY_LIST || !hasGroupScreen()) {
    finish();
    return;
  }

  closeRouting();
  {
    RenderLock lock(*this);
    state_ = GROUP_LIST;
  }
  requestUpdate();
}

// --- Lifecycle ---

void FontDownloadActivity::onEnter() {
  UiListActivity::onEnter();
  WiFi.mode(WIFI_STA);
  if (!autoFamilyName_.empty()) {
    autoStartPending_ = true;
    return;
  }
  preview_ = makeUniqueNoThrow<FontPreview>();
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput, true, false),
                         [this](const ActivityResult& result) { onWifiSelectionComplete(!result.isCancelled); });
}

void FontDownloadActivity::onExit() {
  Activity::onExit();
  preview_.reset();

  if (fontsSuspended_ && (!autoFamilyName_.empty() || WiFi.getMode() == WIFI_MODE_NULL)) {
    // ActivityManager calls onExit with the render lock already held.
    sdFontSystem.ensureLoaded(renderer);
    sdFontSystem.applyUiFont(renderer, SETTINGS.uiFontFamilyName);
    fontsSuspended_ = false;
  }
  if (autoFamilyName_.empty() && WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

void FontDownloadActivity::onWifiSelectionComplete(const bool success) {
  if (!success) {
    finish();
    return;
  }

  const auto restoreFontsAfterAutoFailure = [this]() {
    if (autoFamilyName_.empty() || !fontsSuspended_) return;
    RenderLock lock(*this);
    sdFontSystem.ensureLoaded(renderer);
    sdFontSystem.applyUiFont(renderer, SETTINGS.uiFontFamilyName);
    fontsSuspended_ = false;
  };

  {
    RenderLock lock(*this);
    state_ = LOADING_MANIFEST;
  }
  requestUpdateAndWait();

  if (!autoFamilyName_.empty()) {
    suspendFontsForMutation(autoFamilyName_.c_str());
  }

  if (!fetchAndParseManifest()) {
    // Drop whatever was parsed before the failure: it would otherwise sit in
    // the heap behind the error screen, and leave the retry path pointing at a
    // half-built family table.
    clearManifest();
    restoreFontsAfterAutoFailure();
    {
      RenderLock lock(*this);
      state_ = ERROR;
    }
    requestUpdate();
    return;
  }

  manifestAvailable_ = true;
  if (autoFamilyName_.empty()) openInitialGroup();

  if (!autoFamilyName_.empty()) {
    for (auto& family : families_) {
      if (std::strcmp(str(family.name), autoFamilyName_.c_str()) != 0) continue;
      const auto* installed = sdFontSystem.registry().findFamily(autoFamilyName_);
      if (cjk_font_policy::hasCompleteReaderSizes(
              installed && installed->hasSize(12), installed && installed->hasSize(14),
              installed && installed->hasSize(16), installed && installed->hasSize(18))) {
        clearManifest();
        selectAutoFamilyForReading();
        finish();
        return;
      }
      {
        RenderLock lock(*this);
        currentFileIndex_ = 0;
        currentFileTotal_ = family.fileCount;
      }
      downloadFamily(family);
      if (state_ == ERROR && fontFilesNeedCheck_) {
        clearManifest();
        restoreFontsAfterAutoFailure();
        requestUpdate();
        return;
      }
      if (goHomeRequested_) {
        {
          RenderLock lock(*this);
          state_ = LOADING_MANIFEST;
          clearManifest();
        }
        restoreFontsAfterAutoFailure();
        onGoHome();
        return;
      }
      if (cancelRequested_) {
        {
          RenderLock lock(*this);
          state_ = LOADING_MANIFEST;
          clearManifest();
        }
        restoreFontsAfterAutoFailure();
        finish();
        return;
      }
      if (state_ == COMPLETE) {
        const auto* installedAfter = sdFontSystem.registry().findFamily(autoFamilyName_);
        const bool fullReaderFontReady = cjk_font_policy::hasCompleteReaderSizes(
            installedAfter && installedAfter->hasSize(12), installedAfter && installedAfter->hasSize(14),
            installedAfter && installedAfter->hasSize(16), installedAfter && installedAfter->hasSize(18));
        clearManifest();
        if (!fullReaderFontReady) {
          restoreFontsAfterAutoFailure();
          {
            RenderLock lock(*this);
            state_ = ERROR;
            fontFilesNeedCheck_ = true;
            errorMessage_ = tr(STR_AUTO_FONT_INCOMPLETE_HINT);
          }
          requestUpdate();
          return;
        }
        selectAutoFamilyForReading();
        finish();
      } else {
        {
          RenderLock lock(*this);
          state_ = LOADING_MANIFEST;
          clearManifest();
        }
        restoreFontsAfterAutoFailure();
        {
          RenderLock lock(*this);
          state_ = ERROR;
        }
        requestUpdate();
      }
      return;
    }
    downloadingFamilyIndex_ = -1;
    restoreFontsAfterAutoFailure();
    {
      RenderLock lock(*this);
      state_ = ERROR;
      errorMessage_ = "Font family is missing from the manifest";
    }
    requestUpdate();
    return;
  }
}

// --- Manifest fetching ---

void FontDownloadActivity::clearManifest() {
  // Swap rather than clear: clear() keeps the capacity, and this runs to hand
  // the heap back while the error screen is up. Reverse allocation order.
  std::vector<int>().swap(filteredIndices_);
  std::vector<ManifestFamily>().swap(families_);
  std::vector<StrRef>().swap(scriptGroupLabels_);
  files_.reset();
  fileEntryCount_ = 0;
  stringArena_.reset();
  arenaUsed_ = 0;
  arenaCapacity_ = 0;
  previewFamily_ = -1;
  previewStatus_ = PreviewStatus::Idle;
}

bool FontDownloadActivity::internString(const char* text, StrRef& outRef) {
  if (text == nullptr || *text == '\0') {
    outRef = 0;
    return true;
  }
  const size_t length = std::strlen(text) + 1;
  if (arenaUsed_ + length > arenaCapacity_) {
    LOG_ERR("FONT", "Manifest string arena overflow at %u/%u bytes", arenaUsed_, arenaCapacity_);
    return false;
  }
  outRef = arenaUsed_;
  std::memcpy(stringArena_.get() + arenaUsed_, text, length);
  arenaUsed_ = static_cast<uint32_t>(arenaUsed_ + length);
  return true;
}

bool FontDownloadActivity::fetchAndParseManifest() {
  if (auto* fcm = renderer.getFontCacheManager()) {
    RenderLock lock(*this);
    fcm->releaseSdFontCaches();
  }
  // Rescan installed families before any TLS or JSON buffers exist. The rescan
  // frees and reallocates every registry entry, which fragments the heap if it
  // runs while the manifest DOM and the catalog arena are live.
  clearManifest();
  sdFontSystem.refreshRegistry();

  // Download manifest to a temp file on SD card to avoid holding both
  // TLS buffers and the full JSON string in RAM simultaneously.
  static constexpr const char* MANIFEST_TMP = "/fonts_manifest.tmp";
  if (Storage.exists(MANIFEST_TMP) || Storage.exists("/fonts_manifest.tmp.part")) {
    errorMessage_ = "Font list temporary file exists; remove it first";
    return false;
  }

  if (ESP.getFreeHeap() < HttpDownloader::MIN_TLS_FREE_HEAP ||
      ESP.getMaxAllocHeap() < HttpDownloader::MIN_TLS_MAX_ALLOC) {
    LOG_ERR("FONT", "Low heap for manifest (%u free, %u max block)", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
    errorMessage_ = tr(STR_MEMORY_ERROR);
    return false;
  }

  // No downgradeRedirectsToHttp here, unlike the font transfers below: this
  // response carries the crc32 values that are the only integrity anchor for
  // those plain-HTTP downloads.
  auto result = HttpDownloader::downloadToFile(FONT_MANIFEST_URL, MANIFEST_TMP, nullptr, nullptr, "", "", {}, false,
                                               MAX_MANIFEST_BYTES);
  if (result != HttpDownloader::OK) {
    LOG_ERR("FONT", "Failed to fetch manifest from %s", FONT_MANIFEST_URL);
    errorMessage_ = "Failed to fetch font list";
    Storage.remove(MANIFEST_TMP);
    return false;
  }

  // HTTP client is now closed — TLS buffers freed. Parse JSON from file.
  HalFile manifestFile;
  if (!Storage.openFileForRead("FONT", MANIFEST_TMP, manifestFile)) {
    LOG_ERR("FONT", "Failed to open temp manifest");
    Storage.remove(MANIFEST_TMP);
    errorMessage_ = "Failed to read font list";
    return false;
  }

  const bool parsed = parseManifest(manifestFile);
  manifestFile.close();
  Storage.remove(MANIFEST_TMP);
  return parsed;
}

bool FontDownloadActivity::parseManifest(HalFile& manifestFile) {
  if (manifestFile.fileSize() > MAX_MANIFEST_BYTES) {
    errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
    return false;
  }
  initialScriptGroup_ = -1;
  FontManifestReader reader(manifestFile);
  JsonDocument doc;
  DeserializationError err;
  {
    JsonDocument filter;
    filter["version"] = true;
    filter["baseUrl"] = true;
    filter["scriptGroups"][0]["tag"] = true;
    filter["scriptGroups"][0]["label"] = true;
    if (filter.overflowed()) {
      LOG_ERR("FONT", "OOM building manifest header filter");
      errorMessage_ = tr(STR_MEMORY_ERROR);
      return false;
    }
    err = deserializeJson(doc, reader, DeserializationOption::Filter(filter));
  }
  if (err) {
    LOG_ERR("FONT", "Manifest parse error: %s", err.c_str());
    errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
    return false;
  }

  int version = doc["version"] | 0;
  if (version != FONTS_MANIFEST_VERSION) {
    LOG_ERR("FONT", "Unsupported manifest version: %d", version);
    errorMessage_ = "Unsupported manifest version";
    return false;
  }

  baseUrl_ = doc["baseUrl"] | "";
  if (baseUrl_.size() > 256 || baseUrl_.compare(0, 8, "https://") != 0 || baseUrl_.back() != '/') {
    errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
    return false;
  }
  downloadUrl_.reserve(baseUrl_.size() + 128);

  JsonArray groupsArr = doc["scriptGroups"].as<JsonArray>();
  err = reader.locateFamilies();
  if (err) {
    LOG_ERR("FONT", "Cannot locate manifest families: %s", err.c_str());
    errorMessage_ = err == DeserializationError::NoMemory ? tr(STR_MEMORY_ERROR) : tr(STR_INVALID_FONT_MANIFEST);
    return false;
  }
  JsonDocument filter;
  filter["name"] = true;
  filter["description"] = true;
  filter["scripts"] = true;
  filter["files"][0]["name"] = true;
  filter["files"][0]["size"] = true;
  filter["files"][0]["crc32"] = true;
  if (autoFamilyName_.empty()) {
    filter["preview"]["name"] = true;
    filter["preview"]["size"] = true;
    filter["preview"]["crc32"] = true;
  }
  if (filter.overflowed()) {
    LOG_ERR("FONT", "OOM building manifest family filter");
    errorMessage_ = tr(STR_MEMORY_ERROR);
    return false;
  }
  size_t familyCount = 0;

  // Size the arena and the file table in one pass so neither reallocates while
  // the catalog is built: a mid-build growth would both fragment the heap and
  // invalidate arena pointers already handed out below.
  const size_t groupCount = std::min(groupsArr.size(), MAX_SCRIPT_GROUPS);
  size_t arenaBytes = 1;  // leading terminator makes offset 0 the empty string
  size_t manifestFileCount = 0;
  for (size_t groupIndex = 0; groupIndex < groupCount; groupIndex++) {
    if (!addCatalogBytes(arenaBytes, std::strlen(groupsArr[groupIndex]["label"] | "") + 1, MAX_CATALOG_STRINGS)) {
      errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
      return false;
    }
  }
  JsonDocument entry;
  const auto readFamily = [&] {
    err = reader.nextFamily(entry, filter);
    if (err) {
      LOG_ERR("FONT", "Manifest family parse error: %s", err.c_str());
      errorMessage_ = err == DeserializationError::NoMemory ? tr(STR_MEMORY_ERROR) : tr(STR_INVALID_FONT_MANIFEST);
    }
    return !err && !entry.isNull();
  };
  while (readFamily()) {
    JsonObject fObj = entry.as<JsonObject>();
    if (!acceptsCatalogFamily(fObj, autoFamilyName_, initialScriptTag_)) continue;
    // List actions carry a signed 16-bit row index, including the two bulk actions.
    if (++familyCount > MAX_CATALOG_FAMILIES) {
      LOG_ERR("FONT", "Too many manifest families");
      errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
      return false;
    }
    if (!FontInstaller::isValidFamilyName(fObj["name"] | "") || std::strlen(fObj["name"] | "") > 47 ||
        fObj["files"].size() > 8) {
      errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
      return false;
    }
    if (!addCatalogBytes(arenaBytes, std::strlen(fObj["name"] | "") + 1, MAX_CATALOG_STRINGS) ||
        !addCatalogBytes(arenaBytes, std::strlen(fObj["description"] | "") + 1, MAX_CATALOG_STRINGS) ||
        !addCatalogBytes(arenaBytes, std::strlen(fObj["preview"]["name"] | "") + 1, MAX_CATALOG_STRINGS)) {
      errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
      return false;
    }
    for (JsonObject fileObj : fObj["files"].as<JsonArray>()) {
      if (!addCatalogBytes(arenaBytes, std::strlen(fileObj["name"] | "") + 1, MAX_CATALOG_STRINGS) ||
          !addCatalogBytes(manifestFileCount, 1, MAX_CATALOG_FILES)) {
        errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
        return false;
      }
    }
  }
  if (err) return false;
  stringArena_ = makeUniqueNoThrow<char[]>(arenaBytes);
  if (!stringArena_) {
    LOG_ERR("FONT", "OOM: %zu byte string arena", arenaBytes);
    errorMessage_ = tr(STR_MEMORY_ERROR);
    return false;
  }
  stringArena_[0] = '\0';
  arenaUsed_ = 1;
  arenaCapacity_ = static_cast<uint32_t>(arenaBytes);
  if (manifestFileCount != 0) {
    files_ = makeUniqueNoThrow<ManifestFile[]>(manifestFileCount);
    if (!files_) {
      LOG_ERR("FONT", "OOM: %zu manifest file entries", manifestFileCount);
      errorMessage_ = tr(STR_MEMORY_ERROR);
      return false;
    }
  }

  // With exceptions disabled, vector::reserve aborts on OOM. Check each block
  // against the heap left by the preceding reservations.
  const auto reserveRows = [this](auto& rows, size_t count) {
    if (count <= rows.capacity()) return true;
    const size_t bytes = count * sizeof(rows[0]);
    if (HalMemory::getDefaultHeap().largestBlockBytes < bytes) {
      LOG_ERR("FONT", "OOM: %zu byte manifest table", bytes);
      errorMessage_ = tr(STR_MEMORY_ERROR);
      return false;
    }
    rows.reserve(count);
    return true;
  };
  if (!reserveRows(scriptGroupLabels_, groupCount)) return false;
  if (groupsArr.size() > MAX_SCRIPT_GROUPS) {
    LOG_ERR("FONT", "Manifest declares more than %zu script groups; extra groups ignored", MAX_SCRIPT_GROUPS);
  }
  for (size_t groupIndex = 0; groupIndex < groupCount; groupIndex++) {
    JsonObject groupObj = groupsArr[groupIndex].as<JsonObject>();
    const char* tag = groupObj["tag"] | "";
    const char* label = groupObj["label"] | "";
    if (*tag == '\0' || *label == '\0') {
      LOG_ERR("FONT", "Malformed script group at index %zu", groupIndex);
      errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
      return false;
    }
    StrRef labelRef = 0;
    if (!internString(label, labelRef)) {
      errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
      return false;
    }
    if (initialScriptTag_ == tag) initialScriptGroup_ = static_cast<int>(groupIndex);
    scriptGroupLabels_.push_back(labelRef);
  }

  if (!reserveRows(families_, familyCount) || !reserveRows(filteredIndices_, familyCount)) return false;

  if (!reader.rewindFamilies()) {
    LOG_ERR("FONT", "Cannot rewind manifest families");
    errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
    return false;
  }
  while (readFamily()) {
    JsonObject fObj = entry.as<JsonObject>();
    if (!acceptsCatalogFamily(fObj, autoFamilyName_, initialScriptTag_)) continue;
    if (families_.size() == familyCount) {
      LOG_ERR("FONT", "Manifest family count changed while reading");
      errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
      return false;
    }
    ManifestFamily family;
    if (!internString(fObj["name"] | "", family.name) || !internString(fObj["description"] | "", family.description)) {
      errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
      return false;
    }

    if (!fObj["preview"].isNull()) {
      JsonObject preview = fObj["preview"].as<JsonObject>();
      const char* familyName = str(family.name);
      const char* previewName = preview["name"] | "";
      const size_t nameLength = std::strlen(familyName);
      const uint32_t size = preview["size"] | 0u;
      if (!FontInstaller::isValidFamilyName(familyName) || std::strlen(previewName) != nameLength + 4 ||
          std::strncmp(previewName, familyName, nameLength) != 0 ||
          std::strcmp(previewName + nameLength, ".bmp") != 0 || size < 62 || size > FontPreview::MAX_FILE_BYTES ||
          !preview["crc32"].is<uint32_t>() || !internString(previewName, family.preview.name)) {
        errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
        return false;
      }
      family.preview.size = size;
      family.preview.crc32 = preview["crc32"].as<uint32_t>();
    }

    for (JsonVariant script : fObj["scripts"].as<JsonArray>()) {
      const char* familyTag = script.as<const char*>();
      if (!familyTag) continue;
      for (size_t groupIndex = 0; groupIndex < scriptGroupLabels_.size(); groupIndex++) {
        JsonObject groupObj = groupsArr[groupIndex].as<JsonObject>();
        const char* groupTag = groupObj["tag"] | "";
        if (std::strcmp(familyTag, groupTag) == 0) {
          family.scriptMask |= uint32_t{1} << groupIndex;
          break;
        }
      }
    }

    family.fileStart = fileEntryCount_;
    for (JsonObject fileObj : fObj["files"].as<JsonArray>()) {
      ManifestFile file;
      if (!internString(fileObj["name"] | "", file.name)) {
        errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
        return false;
      }
      file.size = fileObj["size"] | 0u;
      const bool license = isCatalogLicense(str(family.name), str(file.name));
      if (std::strlen(str(file.name)) > 64 || (!license && !FontInstaller::isValidCpfontFilename(str(file.name))) ||
          file.size == 0 || file.size > (license ? 192 * 1024u : 64 * 1024 * 1024u)) {
        errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
        return false;
      }

      if (!fileObj["crc32"].is<uint32_t>()) {
        LOG_ERR("FONT", "Malformed manifest file entry: missing or invalid crc32 for %s", str(file.name));
        errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
        return false;
      }
      file.crc32 = fileObj["crc32"].as<uint32_t>();

      family.totalSize += file.size;
      if (fileEntryCount_ >= manifestFileCount) {
        LOG_ERR("FONT", "Manifest file count changed while reading");
        errorMessage_ = tr(STR_INVALID_FONT_MANIFEST);
        return false;
      }
      files_[fileEntryCount_++] = file;
    }
    family.fileCount = fileEntryCount_ - family.fileStart;

    family.installed = fontInstaller_.isFamilyInstalled(str(family.name));

    // Detect updates by comparing manifest file sizes with files on disk.
    // Not a checksum, but a size mismatch reliably indicates a rebuild in practice.
    if (family.installed) {
      for (uint32_t i = 0; i < family.fileCount; i++) {
        const ManifestFile& file = files_[family.fileStart + i];
        char path[128];
        FontInstaller::buildFontPath(str(family.name), str(file.name), path, sizeof(path));
        HalFile f;
        if (Storage.openFileForRead("FONT", path, f)) {
          size_t actual = f.fileSize();
          f.close();
          if (actual != file.size) {
            family.hasUpdate = true;
            break;
          }
        } else {
          // File missing on disk but family dir exists — treat as update
          family.hasUpdate = true;
          break;
        }
      }
    }

    family.hasUpdate = false;
    families_.push_back(family);
  }

  if (err) return false;

  LOG_DBG("FONT", "Manifest loaded: %zu families, %zu script groups", families_.size(), scriptGroupLabels_.size());
  return true;
}

// --- Download ---

bool FontDownloadActivity::pollTransferInput() {
  mappedInput.update(true);
  x3TransferShortTap_ |= mappedInput.wasX3FirstKeyReleased();
  if (mappedInput.isPressed(MappedInputManager::Button::Back) ||
      mappedInput.wasPressed(MappedInputManager::Button::Back) || x3TransferShortTap_) {
    cancelRequested_ = true;
  }
  if (mappedInput.wasHomeGesture() || mappedInput.consumeX3HomeLongPress()) {
    cancelRequested_ = true;
    goHomeRequested_ = true;
  }
  return cancelRequested_;
}

void FontDownloadActivity::restoreSuspendedFonts() {
  if (!fontsSuspended_) return;
  RenderLock lock(*this);
  sdFontSystem.ensureLoaded(renderer);
  sdFontSystem.applyUiFont(renderer, SETTINGS.uiFontFamilyName);
  fontsSuspended_ = false;
}

void FontDownloadActivity::downloadAll() {
  cancelRequested_ = false;
  for (const int familyIndex : filteredIndices_) {
    if (families_[familyIndex].installed || families_[familyIndex].fileCount == 0) continue;
    const bool wasSuspended = fontsSuspended_;
    downloadFamily(families_[familyIndex]);
    if (state_ == ERROR || cancelRequested_) {
      if (!wasSuspended) restoreSuspendedFonts();
      return;
    }
  }

  {
    RenderLock lock(*this);
    state_ = COMPLETE;
  }
}

void FontDownloadActivity::updateAll() {
  // Existing installations must be removed explicitly before reinstalling.
}

bool FontDownloadActivity::showDownloadAllRow() const {
  for (const int familyIndex : filteredIndices_) {
    if (!families_[familyIndex].installed && families_[familyIndex].fileCount != 0) return true;
  }
  return false;
}

bool FontDownloadActivity::showUpdateAllRow() const { return false; }

int FontDownloadActivity::specialRowCount() const {
  return (showDownloadAllRow() ? 1 : 0) + (showUpdateAllRow() ? 1 : 0);
}

bool FontDownloadActivity::isDownloadAllRow(int index) const { return showDownloadAllRow() && index == 0; }

bool FontDownloadActivity::isUpdateAllRow(int index) const {
  return showUpdateAllRow() && index == (showDownloadAllRow() ? 1 : 0);
}

int FontDownloadActivity::listItemCount() const {
  return filteredIndices_.empty() ? 0 : static_cast<int>(filteredIndices_.size()) + specialRowCount();
}

int FontDownloadActivity::listCount() const {
  switch (state_) {
    case GROUP_LIST:
      return groupListItemCount();
    case FAMILY_LIST:
      return listItemCount();
    case WIFI_SELECTION:
    case LOADING_MANIFEST:
    case DOWNLOADING:
    case COMPLETE:
    case ERROR:
      return 0;
  }
  return 0;
}

int FontDownloadActivity::familyIndexFromList(const int listIndex) const {
  const int filteredIndex = listIndex - specialRowCount();
  if (filteredIndex < 0 || filteredIndex >= static_cast<int>(filteredIndices_.size())) return -1;
  return filteredIndices_[filteredIndex];
}

int FontDownloadActivity::groupMemberCount(const int scriptGroupIndex) const {
  if (scriptGroupIndex < 0 || scriptGroupIndex >= static_cast<int>(scriptGroupLabels_.size())) return 0;
  const uint32_t groupBit = uint32_t{1} << scriptGroupIndex;
  int count = 0;
  for (const auto& family : families_) {
    if (family.scriptMask & groupBit) count++;
  }
  return count;
}

void FontDownloadActivity::buildFilteredIndices(const int groupListIndex) {
  filteredIndices_.clear();
  filteredIndices_.reserve(families_.size());
  if (groupListIndex <= 0) {
    for (int familyIndex = 0; familyIndex < static_cast<int>(families_.size()); familyIndex++) {
      filteredIndices_.push_back(familyIndex);
    }
    return;
  }

  const uint32_t groupBit = uint32_t{1} << (groupListIndex - 1);
  for (int familyIndex = 0; familyIndex < static_cast<int>(families_.size()); familyIndex++) {
    if (families_[familyIndex].scriptMask & groupBit) filteredIndices_.push_back(familyIndex);
  }
}

void FontDownloadActivity::openInitialGroup() {
  if (!initialScriptTag_.empty()) {
    if (initialScriptGroup_ >= 0) {
      enterGroup(initialScriptGroup_ + 1);
      return;
    }
    filteredIndices_.clear();
    RenderLock lock(*this);
    state_ = FAMILY_LIST;
    return;
  }
  if (hasGroupScreen()) {
    RenderLock lock(*this);
    groupNav_.reset();
    state_ = GROUP_LIST;
    return;
  }
  buildFilteredIndices(0);
  RenderLock lock(*this);
  nav.reset();
  state_ = FAMILY_LIST;
}

void FontDownloadActivity::enterGroup(const int groupListIndex) {
  closeRouting();
  buildFilteredIndices(groupListIndex);
  {
    RenderLock lock(*this);
    groupNav_.selected = groupListIndex;
    nav.reset();
    state_ = FAMILY_LIST;
    nav.selected = specialRowCount();
  }
}

size_t FontDownloadActivity::totalDownloadSize() const {
  size_t total = 0;
  for (const int familyIndex : filteredIndices_) {
    if (!families_[familyIndex].installed) total += families_[familyIndex].totalSize;
  }
  return total;
}

size_t FontDownloadActivity::totalUpdateSize() const {
  size_t total = 0;
  for (const int familyIndex : filteredIndices_) {
    if (families_[familyIndex].hasUpdate) total += families_[familyIndex].totalSize;
  }
  return total;
}

// Standard CRC32 matching zlib/Python zlib.crc32().
bool FontDownloadActivity::computeFileCrc32(const char* path, uint32_t& outCrc, const size_t expectedSize) {
  HalFile f;
  if (!Storage.openFileForRead("FONT", path, f)) {
    return false;
  }
  const size_t fileSize = f.fileSize();
  if (expectedSize != 0 && fileSize != expectedSize) {
    f.close();
    return false;
  }
  constexpr size_t BUF_SIZE = 128;
  uint8_t buf[BUF_SIZE];
  uint32_t crc = 0;
  size_t bytesRead = 0;
  while (bytesRead < fileSize) {
    const int n = f.read(buf, BUF_SIZE);
    if (n <= 0) {
      f.close();
      return false;
    }
    bytesRead += static_cast<size_t>(n);
    crc = esp_rom_crc32_le(crc, buf, static_cast<uint32_t>(n));
  }
  f.close();
  outCrc = crc;
  return bytesRead == fileSize;
}

void FontDownloadActivity::suspendFontsForMutation(const char* familyName) {
  if (fontsSuspended_ || (autoFamilyName_.empty() && strcasecmp(familyName, SETTINGS.uiFontFamilyName) != 0 &&
                          strcasecmp(familyName, SETTINGS.sdFontFamilyName) != 0))
    return;
  RenderLock lock(*this);
  sdFontSystem.releaseForStorage(renderer);
  fontsSuspended_ = true;
}

void FontDownloadActivity::selectAutoFamilyForReading() {
  if (autoFamilyName_.empty() ||
      !cjk_font_policy::canSelectReaderFamily(SETTINGS.sdFontFamilyName, SETTINGS.readerFontExplicit))
    return;

  if (std::strcmp(SETTINGS.sdFontFamilyName, autoFamilyName_.c_str()) != 0) {
    snprintf(SETTINGS.sdFontFamilyName, sizeof(SETTINGS.sdFontFamilyName), "%s", autoFamilyName_.c_str());
    SETTINGS.saveToFile();
  }
  RenderLock lock(*this);
  sdFontSystem.ensureLoaded(renderer);
}

void FontDownloadActivity::downloadFamily(ManifestFamily& family) {
  fontFilesNeedCheck_ = false;
  {
    RenderLock lock(*this);
    state_ = DOWNLOADING;
    downloadingFamilyIndex_ = static_cast<int>(&family - families_.data());
    fileProgress_ = 0;
    fileTotal_ = 0;
    cancelRequested_ = false;
    goHomeRequested_ = false;
    x3TransferShortTap_ = false;
  }
  requestUpdateAndWait();

  // Rebuildable SD-font caches (glyph/kern arenas, CJK fallback tables) can
  // hold tens of KB the TLS session needs; release them up front rather than
  // starving the transfer. They repopulate on demand after the download.
  if (auto* fcm = renderer.getFontCacheManager()) {
    RenderLock lock(*this);
    fcm->releaseSdFontCaches();
    LOG_DBG("FONT", "Free heap after SD font cache release: %d bytes", ESP.getFreeHeap());
  }
  suspendFontsForMutation(str(family.name));

  // Check before touching the family directory so a failed update leaves the
  // installed family unchanged.
  if (ESP.getFreeHeap() < HttpDownloader::MIN_TLS_FREE_HEAP ||
      ESP.getMaxAllocHeap() < HttpDownloader::MIN_TLS_MAX_ALLOC) {
    LOG_ERR("FONT", "Low heap for download (%u free, %u max block)", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
    RenderLock lock(*this);
    state_ = ERROR;
    errorMessage_ = tr(STR_MEMORY_ERROR);
    return;
  }

  char familyDir[160];
  const auto createResult = fontInstaller_.createNewFamilyDir(str(family.name), familyDir, sizeof(familyDir));
  if (createResult != FontInstaller::Error::OK) {
    RenderLock lock(*this);
    state_ = ERROR;
    autoFamilyConflict_ = !autoFamilyName_.empty() && createResult == FontInstaller::Error::FAMILY_EXISTS;
    errorMessage_ = createResult == FontInstaller::Error::FAMILY_EXISTS ? tr(STR_FONT_FAMILY_EXISTS_DELETE_FIRST)
                                                                        : tr(STR_FONT_DIRECTORY_CREATE_FAILED);
    return;
  }
  uint32_t createdFiles = 0;

  for (uint32_t i = 0; i < family.fileCount; i++) {
    const ManifestFile& file = files_[family.fileStart + i];
    const bool license = isCatalogLicense(str(family.name), str(file.name));

    {
      RenderLock lock(*this);
      fileProgress_ = 0;
      fileTotal_ = file.size;
    }
    requestUpdateAndWait();

    char destPath[256];
    snprintf(destPath, sizeof(destPath), "%s/%s", familyDir, str(file.name));
    const char* downloadPath = destPath;
    char partPath[264];
    snprintf(partPath, sizeof(partPath), "%s.part", destPath);
    const auto cleanupFailedFile = [&](const bool transferStarted) {
      bool cleaned = true;
      for (uint32_t j = 0; j < createdFiles; ++j) {
        char createdPath[256];
        snprintf(createdPath, sizeof(createdPath), "%s/%s", familyDir, str(files_[family.fileStart + j].name));
        if (Storage.exists(createdPath) && !Storage.remove(createdPath)) cleaned = false;
      }
      if (transferStarted && Storage.exists(partPath) && !Storage.remove(partPath)) cleaned = false;
      // Never recurse: unexpected files must be kept for the user to inspect.
      if (!Storage.rmdir(familyDir)) cleaned = false;
      family.installed = false;
      family.hasUpdate = false;
      if (!cleaned) {
        RenderLock lock(*this);
        fontFilesNeedCheck_ = true;
        state_ = ERROR;
        errorMessage_ = tr(STR_AUTO_FONT_CLEANUP_HINT);
      }
      return cleaned;
    };

    if (Storage.exists(destPath) || Storage.exists(partPath)) {
      if (!cleanupFailedFile(false)) return;
      RenderLock lock(*this);
      state_ = ERROR;
      errorMessage_ = tr(STR_FONT_FILE_EXISTS_DELETE_FIRST);
      return;
    }
    downloadUrl_.assign(baseUrl_).append(str(file.name));

    mappedInput.beginX3TransferInput();
    auto result = HttpDownloader::downloadToFile(
        downloadUrl_, downloadPath,
        [this](size_t downloaded, size_t total) {
          {
            RenderLock lock(*this);
            fileProgress_ = downloaded;
            fileTotal_ = total;
          }
          // Progress arrives on every chunk, and each fast repaint drives the
          // screen's black pixels again; repaint at most every 5 s.
          if (millis() - lastProgressRepaintMs_ >= 5000) {
            lastProgressRepaintMs_ = millis();
            requestUpdate(true);
          }
        },
        // Bulk font transfers follow GitHub's release-asset redirect over plain
        // HTTP: the CRC check below (manifest fetched over TLS) covers
        // integrity, and skipping the second TLS session keeps the C3 heap out
        // of MEMORY_E territory.
        &cancelRequested_, "", "", /*headers=*/{}, /*downgradeRedirectsToHttp=*/true, file.size,
        [this]() { return pollTransferInput(); });
    mappedInput.endX3TransferInput();

    if (result == HttpDownloader::ABORTED) {
      if (!cleanupFailedFile(true)) return;
      if (goHomeRequested_) return;
      {
        RenderLock lock(*this);
        state_ = autoFamilyName_.empty() ? FAMILY_LIST : LOADING_MANIFEST;
      }
      return;
    }

    if (result != HttpDownloader::OK) {
      LOG_ERR("FONT", "Download failed: %s (%d)", str(file.name), result);
      if (!cleanupFailedFile(true)) return;
      RenderLock lock(*this);
      state_ = ERROR;
      errorMessage_ = std::string("Download failed: ") + str(file.name);
      return;
    }

    ++createdFiles;
    uint32_t actualCrc = 0;
    if (!computeFileCrc32(downloadPath, actualCrc, file.size)) {
      LOG_ERR("FONT", "Failed to open file for CRC check: %s", downloadPath);
      if (!cleanupFailedFile(true)) return;
      RenderLock lock(*this);
      state_ = ERROR;
      errorMessage_ = std::string("Failed to compute checksum: ") + str(file.name);
      return;
    }
    if (actualCrc != file.crc32) {
      LOG_ERR("FONT", "CRC32 mismatch for %s: got %08x expected %08x", str(file.name), actualCrc, file.crc32);
      if (!cleanupFailedFile(true)) return;
      RenderLock lock(*this);
      state_ = ERROR;
      errorMessage_ = std::string("Checksum mismatch: ") + str(file.name);
      return;
    }
    LOG_DBG("FONT", "Downloaded %s (size=%u crc32=%08x)", str(file.name), file.size, actualCrc);

    if (!license && !fontInstaller_.validateCpfontFile(downloadPath)) {
      LOG_ERR("FONT", "Invalid .cpfont: %s", downloadPath);
      if (!cleanupFailedFile(true)) return;
      RenderLock lock(*this);
      state_ = ERROR;
      errorMessage_ = std::string("Invalid font file: ") + str(file.name);
      return;
    }
    currentFileIndex_++;
  }

  sdFontSystem.refreshRegistry();
  family.installed = true;
  family.hasUpdate = false;
  // An explicit successful re-download re-enables this default family.
  if (autoFamilyName_.empty()) {
    const uint8_t bit = cjk_font_policy::suppressionBit(str(family.name));
    if (SETTINGS.cjkAutoFontSuppressed & bit) {
      SETTINGS.cjkAutoFontSuppressed &= ~bit;
      SETTINGS.saveToFile();
    }
  }

  {
    RenderLock lock(*this);
    state_ = COMPLETE;
  }
}

void FontDownloadActivity::promptDeleteSelectedFamily() {
  const int pendingDeleteFamilyIndex = familyIndexFromList(nav.selected);
  if (pendingDeleteFamilyIndex < 0 || pendingDeleteFamilyIndex >= static_cast<int>(families_.size())) {
    return;
  }

  std::string heading = tr(STR_DELETE);
  const auto& family = families_[pendingDeleteFamilyIndex];
  std::string body = str(family.name);
  startActivityForResult(std::make_unique<ConfirmationActivity>(renderer, mappedInput, heading, body),
                         [this](const ActivityResult& result) { onDeleteConfirmationResult(result); });
}

void FontDownloadActivity::onDeleteConfirmationResult(const ActivityResult& result) {
  if (result.isCancelled) {
    requestUpdate();
    return;
  }

  const int familyIndex = familyIndexFromList(nav.selected);
  if (familyIndex < 0) {
    requestUpdate();
    return;
  }
  auto& family = families_[familyIndex];

  suspendFontsForMutation(str(family.name));
  const auto deleteResult = fontInstaller_.deleteFamily(str(family.name), /*userRequested=*/true);
  sdFontSystem.refreshRegistry();
  {
    RenderLock lock(*this);
    if (deleteResult != FontInstaller::Error::OK) {
      state_ = ERROR;
      errorMessage_ = "Failed to delete font";
    } else {
      family.installed = false;
      family.hasUpdate = false;
    }
    sdFontSystem.ensureLoaded(renderer);
    sdFontSystem.applyUiFont(renderer, SETTINGS.uiFontFamilyName);
    fontsSuspended_ = false;
  }

  requestUpdate();
}

bool FontDownloadActivity::isSelectedFamilyDeletable() const {
  if (isDownloadAllRow(nav.selected) || isUpdateAllRow(nav.selected)) return false;
  if (nav.selected < specialRowCount() || nav.selected >= listItemCount()) return false;
  const auto& family = families_[familyIndexFromList(nav.selected)];
  return family.installed && !family.hasUpdate;
}

void FontDownloadActivity::showFontActions(const int familyIndex) {
  const char* options[] = {tr(STR_USE_FONT), tr(STR_DELETE), tr(STR_CANCEL)};
  fontActions_.show(tr(STR_FONT_FAMILY), str(families_[familyIndex].name), options, 3, 0,
                    [this, familyIndex](const int option) {
                      if (option == 0) useFamily(familyIndex);
                      if (option == 1) promptDeleteSelectedFamily();
                    });
  requestUpdate();
}

void FontDownloadActivity::useFamily(const int familyIndex) {
  if (familyIndex < 0 || familyIndex >= static_cast<int>(families_.size())) return;
  const auto& family = families_[familyIndex];
  if (!family.installed) return;
  const char* name = str(family.name);
  if (!FontInstaller::isValidFamilyName(name) || std::strlen(name) >= sizeof(SETTINGS.sdFontFamilyName)) {
    LOG_ERR("FONT", "Invalid reader font family name");
    return;
  }
  {
    RenderLock lock(*this);
    std::snprintf(SETTINGS.sdFontFamilyName, sizeof(SETTINGS.sdFontFamilyName), "%s", name);
    SETTINGS.readerFontExplicit = true;
  }
  SETTINGS.saveToFile();
  // Manual catalog exit already restarts after releasing Wi-Fi. The selected
  // font is loaded at boot, without the catalog and TLS buffers competing for RAM.
  finish();
}

void FontDownloadActivity::activateSelected() {
  if (filteredIndices_.empty()) return;
  pendingUseFamily_ = -1;
  if (isDownloadAllRow(nav.selected)) {
    currentFileIndex_ = 0;
    currentFileTotal_ = 0;
    for (const int familyIndex : filteredIndices_) {
      if (!families_[familyIndex].installed) currentFileTotal_ += families_[familyIndex].fileCount;
    }
    downloadAll();
  } else if (isUpdateAllRow(nav.selected)) {
    currentFileIndex_ = 0;
    currentFileTotal_ = 0;
    for (const int familyIndex : filteredIndices_) {
      if (families_[familyIndex].hasUpdate) currentFileTotal_ += families_[familyIndex].fileCount;
    }
    updateAll();
  } else {
    // The special rows disappear when a download starts, so a stale selection
    // can map past the family table.
    const int familyIndex = familyIndexFromList(nav.selected);
    if (familyIndex < 0 || familyIndex >= static_cast<int>(families_.size())) return;
    auto& family = families_[familyIndex];
    if (!family.installed && family.fileCount == 0) return;
    if (!family.installed) {
      currentFileIndex_ = 0;
      currentFileTotal_ = family.fileCount;
      pendingUseFamily_ = familyIndex;
      const bool wasSuspended = fontsSuspended_;
      downloadFamily(family);
      if ((state_ == ERROR || cancelRequested_) && !wasSuspended) restoreSuspendedFonts();
    } else {
      showFontActions(familyIndex);
      return;
    }
  }
  if (goHomeRequested_ && !(state_ == ERROR && fontFilesNeedCheck_)) {
    {
      RenderLock lock(*this);
      state_ = LOADING_MANIFEST;
      clearManifest();
    }
    onGoHome();
    return;
  }
  requestUpdateAndWait();
}

int FontDownloadActivity::previewBandHeight() const {
  if (!preview_ || state_ != FAMILY_LIST || filteredIndices_.empty()) return 0;
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int caption = renderer.getLineHeight(UI_10_FONT_ID) + metrics.verticalSpacing * 2;
  const int available =
      renderer.getScreenHeight() - metrics.topPadding - metrics.headerHeight - metrics.buttonHintsHeight - caption - 80;
  return caption + std::clamp(available, 0, FontPreview::MAX_PREVIEW_HEIGHT);
}

bool FontDownloadActivity::handlePreview() {
  if (!preview_ || state_ != FAMILY_LIST) return false;
  const int selected = familyIndexFromList(nav.selected);
  if (selected != previewFamily_) {
    {
      RenderLock lock(*this);
      previewFamily_ = selected;
      previewChangedMs_ = millis();
      previewStatus_ = PreviewStatus::Idle;
      if (selected >= 0) {
        const auto& family = families_[selected];
        previewStatus_ = family.preview.name != 0 ? PreviewStatus::Waiting : PreviewStatus::Unavailable;
      }
    }
    requestUpdate();
  }
  // Do not start a network request while a navigation gesture is still held.
  if (previewStatus_ != PreviewStatus::Waiting || millis() - previewChangedMs_ < 450) return false;
  for (const auto button : {MappedInputManager::Button::NavPrevious, MappedInputManager::Button::NavNext,
                            MappedInputManager::Button::Back, MappedInputManager::Button::Confirm}) {
    if (mappedInput.isPressed(button) || mappedInput.wasPressed(button) || mappedInput.wasReleased(button))
      return false;
  }
  int touchX = 0;
  int touchY = 0;
  if (mappedInput.wasScreenTapped(touchX, touchY) || mappedInput.isScreenTouchHeld(touchX, touchY) ||
      mappedInput.wasScreenTouchReleased()) {
    return false;
  }
  loadPreview();
  return true;
}

void FontDownloadActivity::loadPreview() {
  if (previewFamily_ < 0 || previewFamily_ >= static_cast<int>(families_.size())) return;
  const auto& family = families_[previewFamily_];
  const auto setStatus = [this](const PreviewStatus status) {
    {
      RenderLock lock(*this);
      previewStatus_ = status;
    }
    requestUpdate();
  };
  uint32_t crc = 0;
  if (computeFileCrc32(previewPath_, crc, family.preview.size) && crc == family.preview.crc32) {
    setStatus(PreviewStatus::Ready);
    return;
  }
  if (WiFi.status() != WL_CONNECTED || !Storage.ensureDirectoryExists("/.crosspoint")) {
    setStatus(PreviewStatus::Unavailable);
    return;
  }
  if (Storage.exists(previewPath_) || Storage.exists("/.crosspoint/font-preview.bmp.part")) {
    setStatus(PreviewStatus::Unavailable);
    return;
  }
  cancelRequested_ = false;
  goHomeRequested_ = false;
  x3TransferShortTap_ = false;
  setStatus(PreviewStatus::Loading);
  requestUpdateAndWait();
  if (auto* fcm = renderer.getFontCacheManager()) {
    RenderLock lock(*this);
    fcm->releaseSdFontCaches();
  }
  if (ESP.getFreeHeap() < HttpDownloader::MIN_TLS_FREE_HEAP ||
      ESP.getMaxAllocHeap() < HttpDownloader::MIN_TLS_MAX_ALLOC) {
    setStatus(PreviewStatus::Unavailable);
    return;
  }
  downloadUrl_.assign(baseUrl_).append(str(family.preview.name));
  mappedInput.beginX3TransferInput();
  const auto result = HttpDownloader::downloadToFile(downloadUrl_, previewPath_, nullptr, &cancelRequested_, "", "", {},
                                                     /*downgradeRedirectsToHttp=*/true, family.preview.size,
                                                     [this]() { return pollTransferInput(); });
  mappedInput.endX3TransferInput();
  const bool valid = result == HttpDownloader::OK && computeFileCrc32(previewPath_, crc, family.preview.size) &&
                     crc == family.preview.crc32;
  if (!valid) Storage.remove(previewPath_);
  setStatus(valid ? PreviewStatus::Ready : PreviewStatus::Unavailable);
  if (goHomeRequested_) {
    onGoHome();
  } else if (cancelRequested_ && !x3TransferShortTap_) {
    onBackButton();
  }
}

void FontDownloadActivity::drawPreview() {
  const int band = previewBandHeight();
  if (band == 0) return;
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int top = metrics.topPadding + metrics.headerHeight;
  const int caption = renderer.getLineHeight(UI_10_FONT_ID) + metrics.verticalSpacing;
  const int selected = familyIndexFromList(nav.selected);
  char label[128];
  if (selected >= 0) {
    snprintf(label, sizeof(label), "%s: %s", tr(STR_PREVIEW), str(families_[selected].name));
  } else {
    snprintf(label, sizeof(label), "%s", tr(STR_PREVIEW));
  }
  renderer.drawCenteredText(UI_10_FONT_ID, top + metrics.verticalSpacing, label);
  const int imageTop = top + caption;
  const int imageHeight = band - caption - metrics.verticalSpacing;
  const int inset = metrics.verticalSpacing;
  const Rect safeArea = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  if (selected == previewFamily_ && previewStatus_ == PreviewStatus::Ready &&
      preview_->draw(renderer, previewPath_, safeArea.x + inset, imageTop, safeArea.width - inset * 2, imageHeight)) {
    return;
  }
  const char* message = tr(STR_FONT_PREVIEW_UNAVAILABLE);
  if (selected < 0) {
    message = tr(STR_FONT_PREVIEW_HINT);
  } else if (selected != previewFamily_ || previewStatus_ == PreviewStatus::Waiting ||
             previewStatus_ == PreviewStatus::Loading) {
    message = tr(STR_LOADING);
  }
  renderer.drawCenteredText(UI_10_FONT_ID, imageTop + std::max(0, (imageHeight - caption) / 2), message);
}

void FontDownloadActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  // Content below the GUI.drawHeader band, above the button hints.
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight + previewBandHeight()), 0,
                  static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  if (state_ == FAMILY_LIST && filteredIndices_.empty()) {
    screen.centeredText(tr(STR_NO_FONTS_AVAILABLE), screen.theme().bodyText);
    return;
  }

  fui::ListProps props;
  props.rowProvider = &FontDownloadActivity::provideRow;
  props.rowProviderCtx = this;
  props.count = static_cast<uint16_t>(listCount());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;               // air between the status and the row edge
  syncListViewport(screen, props);
  screen.list(props);
}

void FontDownloadActivity::provideRow(void* context, const uint16_t index, fui::ListItem& item) {
  auto* self = static_cast<FontDownloadActivity*>(context);
  if (index >= self->listCount()) return;
  item.actionValue = static_cast<int16_t>(index);
  if (self->state_ == GROUP_LIST) {
    item.label = index == 0 ? tr(STR_ALL_FONTS) : self->str(self->scriptGroupLabels_[index - 1]);
    const int count = index == 0 ? static_cast<int>(self->families_.size()) : self->groupMemberCount(index - 1);
    snprintf(self->rowValue_, sizeof(self->rowValue_), "%d", count);
    item.value = self->rowValue_;
    return;
  }
  if (self->isDownloadAllRow(index) || self->isUpdateAllRow(index)) {
    const bool download = self->isDownloadAllRow(index);
    item.label = download ? tr(STR_DOWNLOAD_ALL) : tr(STR_UPDATE_ALL);
    formatSizeTo(self->rowValue_, sizeof(self->rowValue_),
                 download ? self->totalDownloadSize() : self->totalUpdateSize());
    item.value = self->rowValue_;
    return;
  }
  const auto& family = self->families_[self->familyIndexFromList(index)];
  item.label = self->str(family.name);
  if (family.description != 0) item.subtitle = self->str(family.description);
  if (std::strcmp(SETTINGS.sdFontFamilyName, self->str(family.name)) == 0) {
    item.value = tr(STR_SELECTED);
  } else if (family.hasUpdate) {
    item.value = tr(STR_UPDATE_AVAILABLE);
  } else if (family.installed) {
    item.value = tr(STR_INSTALLED);
  } else if (family.fileCount == 0) {
    item.value = tr(STR_FONT_UNAVAILABLE);
  }
}

// --- Input handling ---

bool FontDownloadActivity::handleCustomInput() {
  if (fontActions_.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  if (autoStartPending_) {
    autoStartPending_ = false;
    onWifiSelectionComplete(WiFi.status() == WL_CONNECTED);
    return true;
  }

  if (state_ == GROUP_LIST || state_ == FAMILY_LIST) {
    if (handlePreview()) return true;
    // The base list protocol (Back/Confirm, touch routing, swipe scroll,
    // button navigation) handles both list states.
    return false;
  }

  if (state_ == COMPLETE) {
    if (pendingUseFamily_ >= 0 && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      useFamily(pendingUseFamily_);
      return true;
    }
    int x = 0;
    int y = 0;
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
        mappedInput.wasReleased(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(x, y)) {
      {
        RenderLock lock(*this);
        state_ = FAMILY_LIST;
      }
      requestUpdate();
    }
  } else if (state_ == ERROR) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      if (!autoFamilyName_.empty() || !manifestAvailable_) {
        clearManifest();
        finish();
        return true;
      }
      {
        RenderLock lock(*this);
        state_ = FAMILY_LIST;
      }
      requestUpdate();
    } else {
      int x = 0;
      int y = 0;
      if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(x, y)) {
        if (!autoFamilyName_.empty() || !manifestAvailable_) {
          clearManifest();
          finish();
        } else {
          RenderLock lock(*this);
          state_ = FAMILY_LIST;
        }
        requestUpdate();
      }
    }
  }

  return true;
}

// --- Rendering ---

void FontDownloadActivity::formatSizeTo(char* buffer, const size_t capacity, const size_t bytes) {
  if (bytes >= 1024 * 1024) {
    snprintf(buffer, capacity, "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
  } else if (bytes >= 1024) {
    snprintf(buffer, capacity, "%.0f KB", static_cast<double>(bytes) / 1024.0);
  } else {
    snprintf(buffer, capacity, "%zu B", bytes);
  }
}

std::string FontDownloadActivity::formatSize(size_t bytes) {
  char buf[32];
  formatSizeTo(buf, sizeof(buf), bytes);
  return buf;
}

void FontDownloadActivity::drawChrome() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto pageWidth = renderer.getScreenWidth();

  const char* headerSubtitle = nullptr;
  if (state_ == FAMILY_LIST && !scriptGroupLabels_.empty()) {
    const int scriptGroupIndex = groupNav_.selected - 1;
    headerSubtitle = scriptGroupIndex >= 0 && scriptGroupIndex < static_cast<int>(scriptGroupLabels_.size())
                         ? str(scriptGroupLabels_[scriptGroupIndex])
                         : tr(STR_ALL_FONTS);
  }
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_FONT_BROWSER),
                 headerSubtitle);
  drawPreview();
}

void FontDownloadActivity::drawFooter() {
  if (state_ == GROUP_LIST) {
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_OPEN), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  } else if (state_ == FAMILY_LIST) {
    const bool hasVisibleFamilies = !filteredIndices_.empty();
    const int selected = familyIndexFromList(nav.selected);
    const bool unavailable = selected >= 0 && families_[selected].fileCount == 0 && !families_[selected].installed;
    const char* confirmLabel = !hasVisibleFamilies || unavailable ? ""
                               : isSelectedFamilyDeletable()      ? tr(STR_OPEN)
                               : isUpdateAllRow(nav.selected)     ? tr(STR_UPDATE)
                                                                  : tr(STR_DOWNLOAD);
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), confirmLabel, hasVisibleFamilies ? tr(STR_DIR_UP) : "",
                                              hasVisibleFamilies ? tr(STR_DIR_DOWN) : "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  }
}

void FontDownloadActivity::render(RenderLock&& lock) {
  if (fontActions_.processRender(renderer, mappedInput)) return;
  if (state_ == GROUP_LIST || state_ == FAMILY_LIST) {
    UiListActivity::render(std::move(lock));
    return;
  }

  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto pageWidth = renderer.getScreenWidth();
  const auto pageHeight = renderer.getScreenHeight();
  const auto lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const auto centerY = (pageHeight - lineHeight) / 2;
  // Each file starts with a synchronous zero-progress frame containing its name and controls.
  const bool progressOnly = state_ == DOWNLOADING && fileProgress_ > 0;
  const int barY = centerY + metrics.verticalSpacing;
  const int barHeight = metrics.progressBarHeight + BaseTheme::PROGRESS_LABEL_GAP + lineHeight;
  if (progressOnly) {
    renderer.fillRect(0, barY, pageWidth, barHeight, false);
  } else {
    renderer.clearScreen();
    drawChrome();
  }

  if (state_ == LOADING_MANIFEST) {
    renderer.drawCenteredText(UI_10_FONT_ID, centerY, tr(STR_LOADING_FONT_LIST));
  } else if (state_ == DOWNLOADING) {
    if (!progressOnly) {
      const auto& family = families_[downloadingFamilyIndex_];

      std::string statusText = std::string(tr(STR_DOWNLOADING)) + " " + str(family.name) + " (" +
                               std::to_string(currentFileIndex_ + 1) + "/" + std::to_string(currentFileTotal_) + ")";
      renderer.drawCenteredText(UI_10_FONT_ID, centerY - lineHeight, statusText.c_str());
    }

    float progress = 0;
    if (fileTotal_ > 0) {
      progress = static_cast<float>(fileProgress_) / static_cast<float>(fileTotal_);
    }

    GUI.drawProgressBar(
        renderer,
        Rect{metrics.contentSidePadding, barY, pageWidth - metrics.contentSidePadding * 2, metrics.progressBarHeight},
        static_cast<int>(progress * 100), 100);
    if (progressOnly) {
      renderer.displayWindow(0, barY, pageWidth, barHeight);
      return;
    }

    const auto labels = mappedInput.mapLabels(tr(STR_CANCEL), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  } else if (state_ == COMPLETE) {
    renderer.drawCenteredText(UI_10_FONT_ID, centerY, tr(STR_FONT_INSTALLED), true, EpdFontFamily::BOLD);
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), pendingUseFamily_ >= 0 ? tr(STR_USE_FONT) : "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  } else if (state_ == ERROR) {
    if (autoFamilyConflict_) {
      const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
      const int top = std::max(safe.y, metrics.topPadding + metrics.headerHeight);
      const Rect bounds{safe.x + metrics.contentSidePadding, top,
                        std::max(0, safe.width - 2 * metrics.contentSidePadding),
                        std::max(0, safe.y + safe.height - top)};
      const std::string message = std::string(tr(STR_AUTO_FONT_CONFLICT_HINT)) + " " + autoFamilyName_;
      UITheme::drawCenteredWrappedText(renderer, bounds, UI_10_FONT_ID, message.c_str(), 10, true,
                                       EpdFontFamily::REGULAR, UITheme::TextVerticalAlignment::CENTER);
    } else if (fontFilesNeedCheck_) {
      const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
      const int top = std::max(safe.y, metrics.topPadding + metrics.headerHeight);
      const Rect bounds{safe.x + metrics.contentSidePadding, top,
                        std::max(0, safe.width - 2 * metrics.contentSidePadding),
                        std::max(0, safe.y + safe.height - top)};
      const std::string message = errorMessage_ + " " + autoFamilyName_;
      UITheme::drawCenteredWrappedText(renderer, bounds, UI_10_FONT_ID, message.c_str(), 10, true,
                                       EpdFontFamily::REGULAR, UITheme::TextVerticalAlignment::CENTER);
    } else {
      renderer.drawCenteredText(UI_10_FONT_ID, centerY - lineHeight, tr(STR_FONT_INSTALL_FAILED), true,
                                EpdFontFamily::BOLD);
      if (!errorMessage_.empty()) {
        renderer.drawCenteredText(UI_10_FONT_ID, centerY + metrics.verticalSpacing, errorMessage_.c_str());
      }
    }
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_BACK), "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  }

  renderer.displayBuffer();
}
