#include "LaterReadingStore.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>

#include "LaterReadingJson.h"
#include "LaterReadingLocale.h"
#include "LaterReadingSyncLog.h"
#include "network/HttpDownloader.h"
#ifdef ESP_PLATFORM
#include <Memory.h>
#include <SecureHttpClient.h>
#include <WiFi.h>

#include "network/WifiPowerSaveGuard.h"
#endif

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>
#include <utility>

namespace later {
namespace {

constexpr const char* kStatePath = "/later-reading/state.json";
constexpr const char* kCurrentPath = "/later-reading/current.txt";
constexpr const char* kGenerationsPath = "/later-reading/generations";
constexpr const char* kArticlesPath = "articles";
class SyncLog {
 public:
  SyncLog() : file_(Storage.open(kSyncLogPath, O_WRONLY | O_APPEND)), available_(file_.isOpen()) {}
  ~SyncLog() {
    if (!available_) return;
    file_.flush();
    file_.close();
  }
  void line(const char* text) {
    if (!available_) return;
    writeSyncLogText(file_, text, strlen(text));
    file_.flush();
  }
  void event(const char* phase, const std::string& value) {
    if (!available_) return;
    char prefix[48];
    const int size = snprintf(prefix, sizeof(prefix), "%s: ", phase);
    const size_t prefixLength = size > 0 ? std::min(static_cast<size_t>(size), sizeof(prefix) - 1) : 0;
    size_t offset = 0;
    while (offset <= value.size()) {
      const size_t newline = value.find('\n', offset);
      const size_t end = newline == std::string::npos ? value.size() : newline;
      writeSyncLogPrefix(file_);
      if (offset == 0 && prefixLength) file_.write(prefix, prefixLength);
      if (end > offset) file_.write(value.data() + offset, end - offset);
      file_.write("\n", 1);
      if (newline == std::string::npos) break;
      offset = newline + 1;
    }
    file_.flush();
  }

 private:
  HalFile file_;
  bool available_ = false;
};

enum class FetchFailure { None, Dns, Tls, Http, TooLarge, FileIo, Memory, Transfer };

struct FetchResult {
  FetchFailure failure = FetchFailure::None;
  int status = 0;
  unsigned freeHeap = 0;
  unsigned maxAlloc = 0;
  int64_t epoch = 0;
};

constexpr uint32_t kMinArticleFreeHeap = 24000;
constexpr uint32_t kMinArticleMaxAlloc = 18000;

#ifdef ESP_PLATFORM
struct SyncHttpSession {
  WifiPowerSaveGuard psGuard;
  std::unique_ptr<freeink::SecureHttpClient> client;

  bool init() {
    client = makeUniqueNoThrow<freeink::SecureHttpClient>();
    if (!client) return false;
    client->setTimeout(15000);
    // Match HttpDownloader / PluginHttp: wolfSSL has no CA bundle wired up, and
    // system mbedTLS cannot fit its 16KB+ contiguous handshake buffers in X3 RAM.
    client->setInsecure();
    client->setFollowRedirects(0);
    client->setReuse(true);
    client->setUserAgent("CrossPoint-ESP32-" CROSSPOINT_VERSION);
    return true;
  }

  void close() {
    if (client) {
      client->end();
      client.reset();
    }
  }
};
#else
struct SyncHttpSession {
  bool init() { return true; }
  void close() {}
};
#endif

std::string fetchFailureText(const FetchResult& result) {
  switch (result.failure) {
    case FetchFailure::Dns:
      return "DNS 解析失败";
    case FetchFailure::Tls:
      return "TLS 握手或连接失败";
    case FetchFailure::Http:
      return "HTTP 响应异常 (" + std::to_string(result.status) + ")";
    case FetchFailure::TooLarge:
      return "下载内容超出大小限制";
    case FetchFailure::FileIo:
      return "SD 卡读写失败";
    case FetchFailure::Memory:
      return "TLS 握手内存不足";
    case FetchFailure::Transfer:
      return "网络传输中断";
    case FetchFailure::None:
      return {};
  }
  return "网络请求失败";
}

FetchResult fetchJson(SyncHttpSession& session, const std::string& url, const std::string& dest, size_t limit) {
#ifdef ESP_PLATFORM
  // Only the unpublished generation is writable. Never follow redirects.
  if (!session.client)
    return {FetchFailure::Memory, 0, static_cast<unsigned>(ESP.getFreeHeap()),
            static_cast<unsigned>(ESP.getMaxAllocHeap()), static_cast<int64_t>(time(nullptr))};
  freeink::SecureHttpClient& http = *session.client;
  if (!http.begin(url))
    return {FetchFailure::Transfer, 0, static_cast<unsigned>(ESP.getFreeHeap()),
            static_cast<unsigned>(ESP.getMaxAllocHeap()), static_cast<int64_t>(time(nullptr))};

  HalFile file;
  bool fileOpened = false;
  bool tooLarge = false;
  bool fileError = false;
  size_t total = 0;
  const int status = http.GET([&](const uint8_t* data, const size_t len) -> bool {
    const int st = http.getStatus();
    if (st != 200) return false;
    if (http.hasContentLength() && http.getContentLength() > limit) {
      tooLarge = true;
      return false;
    }
    if (len > limit - total) {
      tooLarge = true;
      return false;
    }
    if (!fileOpened) {
      if (!Storage.openFileForWrite("LATER", dest, file)) {
        fileError = true;
        return false;
      }
      fileOpened = true;
    }
    if (len > 0 && file.write(data, len) != len) {
      fileError = true;
      return false;
    }
    total += len;
    return true;
  });
  if (fileOpened && !file.close()) fileError = true;

  const unsigned freeHeap = static_cast<unsigned>(ESP.getFreeHeap());
  const unsigned maxAlloc = static_cast<unsigned>(ESP.getMaxAllocHeap());
  const int64_t epoch = static_cast<int64_t>(time(nullptr));

  if (tooLarge) return {FetchFailure::TooLarge, status, freeHeap, maxAlloc, epoch};
  if (fileError) return {FetchFailure::FileIo, status, freeHeap, maxAlloc, epoch};
  if (status < 0) {
    if (WiFi.status() != WL_CONNECTED) {
      return {FetchFailure::Transfer, status, freeHeap, maxAlloc, epoch};
    }
    if (freeHeap < HttpDownloader::MIN_TLS_FREE_HEAP || maxAlloc < HttpDownloader::MIN_TLS_MAX_ALLOC) {
      return {FetchFailure::Memory, status, freeHeap, maxAlloc, epoch};
    }
    if (!freeink::hostResolves("raw.githubusercontent.com")) {
      return {FetchFailure::Dns, status, freeHeap, maxAlloc, epoch};
    }
    return {FetchFailure::Tls, status, freeHeap, maxAlloc, epoch};
  }
  if (status != 200) return {FetchFailure::Http, status, freeHeap, maxAlloc, epoch};
  if (!total || !http.responseComplete() || (http.hasContentLength() && total != http.getContentLength())) {
    return {FetchFailure::Transfer, status, freeHeap, maxAlloc, epoch};
  }
  return {};
#else
  (void)session;
  const auto result = HttpDownloader::downloadToFile(url, dest, nullptr, nullptr, "", "", {}, false, limit);
  if (result == HttpDownloader::OK) return {};
  if (result == HttpDownloader::FILE_ERROR) return {FetchFailure::FileIo, 0};
  return {FetchFailure::Transfer, 0};
#endif
}

bool isGenerationId(const std::string& value) {
  if (value.empty() || value.size() > 64) return false;
  return std::all_of(value.begin(), value.end(), [](const unsigned char c) { return std::isalnum(c) || c == '-'; });
}

bool validateSegments(const JsonVariantConst segments, bool requireText, size_t& segmentCount) {
  if (!segments.is<JsonArrayConst>()) return false;
  const JsonArrayConst array = segments.as<JsonArrayConst>();
  if (array.size() == 0) return false;
  for (JsonVariantConst item : array) {
    const char* text = item["text"] | "";
    if (requireText && text[0] == '\0') return false;
    const char* reading = item["reading"] | "";
    if (std::strlen(text) > 4096 || std::strlen(reading) > 512) return false;
    ++segmentCount;
  }
  return true;
}

}  // namespace

bool LaterReadingStore::readConfig(std::string& error) {
  std::string env;
  if (Storage.exists("/.env")) {
    HalFile envFile;
    if (!Storage.openFileForRead("LATERC", "/.env", envFile)) {
      error = "无法读取 SD 卡 /.env 配置";
      return false;
    }
    const size_t size = envFile.fileSize();
    envFile.close();
    if (size > 8192) {
      error = "later-reading configuration is too large or invalid";
      return false;
    }
    if (size > 0 && !Storage.readFileToString("LATERC", "/.env", 8192, env)) {
      error = "无法读取 SD 卡 /.env 配置";
      return false;
    }
  }
  return parseRepoConfig(env, config_, error);
}

// Match SDCardManager::replaceFile: a surviving backup means publication did not finish.
// Only restore after validating it. On rename failure the backup remains for retry.
static bool restoreBackup(const char* path, const char* backup) {
  return (!Storage.exists(path) || Storage.remove(path)) && Storage.rename(backup, path);
}

void LaterReadingStore::releaseCatalog() {
  std::vector<ArticleSummary>().swap(articles_);
  std::vector<std::string>().swap(categories_);
}

bool LaterReadingStore::load(std::string& error) {
  error.clear();
  const bool configOk = readConfig(error);
  const std::string configError = error;
  if (!configOk) {
    std::string ignored;
    parseRepoConfig("", config_, ignored);
  }
  const auto liveFilter = filter_;
  const auto liveCategory = filtersPending_ ? selectedCategory_ : std::string();
  stateWritable_ = loadState();
  if (filtersPending_) {
    filter_ = liveFilter;
    selectedCategory_ = liveCategory;
  }
  const bool catalogOk = loadCatalog(error);
  if (!configOk) error = configError;
  if (!stateWritable_) error = "无法读取稍后阅读设置，已禁止覆盖";
  return configOk && catalogOk && stateWritable_;
}

bool LaterReadingStore::loadState() {
  constexpr auto backup = "/later-reading/state.json.bak";
  const bool recover = Storage.exists(backup);
  if (!recover && !Storage.exists(kStatePath)) {
    favorites_.clear();
    filter_ = Filter::All;
    selectedCategory_ = "all";
    rubyEnabled_ = false;
    translationEnglish_ = false;
    lastSync_.clear();
    return true;
  }
  std::string content;
  if (!Storage.readFileToString("LATER", recover ? backup : kStatePath, 16 * 1024, content)) return false;
  JsonDocument doc;
  if (deserializeJson(doc, content) || doc["version"] != 1 || !doc["ruby"].is<bool>() || !doc["filter"].is<int>() ||
      !doc["category"].is<const char*>() || !doc["last_sync"].is<const char*>() || !doc["favorites"].is<JsonArray>()) {
    return false;
  }
  if (!doc["translation_language"].isNull() && doc["translation_language"] != "en" &&
      doc["translation_language"] != "zh-Hans")
    return false;
  const int filter = doc["filter"].as<int>();
  const auto ids = doc["favorites"].as<JsonArrayConst>();
  if (filter < 0 || filter > static_cast<int>(Filter::Latest) || ids.size() > kMaxArticles) return false;
  std::vector<std::string> favorites;
  favorites.reserve(ids.size());
  for (JsonVariantConst item : ids) {
    const auto id = item.as<JsonString>();
    if (!id || id.size() != strlen(id.c_str()) || !isSafeId(id.c_str()) ||
        std::find(favorites.begin(), favorites.end(), id.c_str()) != favorites.end())
      return false;
    favorites.emplace_back(id.c_str());
  }
  if (recover) restoreBackup(kStatePath, backup);
  favorites_.swap(favorites);
  rubyEnabled_ = doc["ruby"].as<bool>();
  translationEnglish_ = doc["translation_language"] == "en";
  filter_ = static_cast<Filter>(filter);
  selectedCategory_ = doc["category"].as<const char*>();
  lastSync_ = doc["last_sync"].as<const char*>();
  return true;
}

bool LaterReadingStore::saveState() {
  if (!stateWritable_ || Storage.exists("/later-reading/state.json.bak")) return false;
  JsonDocument doc;
  doc["version"] = 1;
  doc["ruby"] = rubyEnabled_;
  doc["translation_language"] = translationLanguage();
  doc["filter"] = static_cast<int>(filter_);
  doc["category"] = selectedCategory_;
  doc["last_sync"] = lastSync_;
  JsonArray array = doc["favorites"].to<JsonArray>();
  for (const auto& id : favorites_) {
    if (!array.add(id)) return false;
  }
  if (doc.overflowed()) return false;
  const size_t expected = measureJson(doc);
  String serialized;
  if (!expected || expected > 16 * 1024 || serializeJson(doc, serialized) != expected ||
      serialized.length() != expected)
    return false;
  const std::string temp = std::string(kStatePath) + ".tmp";
  if (!Storage.ensureDirectoryExists(kRootPath) || !Storage.writeFile(temp.c_str(), serialized)) {
    Storage.remove(temp.c_str());
    return false;
  }
  if (!Storage.replaceFile(temp.c_str(), kStatePath)) {
    Storage.remove(temp.c_str());
    return false;
  }
  filtersPending_ = false;
  return true;
}

std::string LaterReadingStore::sourceJsonPath(const ArticleSummary& article) const {
  return std::string(kRootPath) + "/generations/" + generation_ + "/" + article.path;
}

bool LaterReadingStore::isFavorite(const std::string& id) const {
  return std::find(favorites_.begin(), favorites_.end(), id) != favorites_.end();
}

bool LaterReadingStore::setFilter(const Filter filter) {
  if (!ensureStateLoaded()) return false;
  const auto previous = filter_;
  filter_ = filter;
  if (saveState()) return true;
  filter_ = previous;
  return false;
}

bool LaterReadingStore::resetFiltersForSync() {
  const bool loaded = ensureStateLoaded();
  const bool changed = !loaded || filter_ != Filter::All || (selectedCategory_ != "all" && !selectedCategory_.empty());
  filtersPending_ = filtersPending_ || changed;
  filter_ = Filter::All;
  selectedCategory_ = "all";
  return !filtersPending_ || (loaded && saveState());
}

bool LaterReadingStore::setSelectedCategory(const std::string& category) {
  const std::string requestedCategory = category;
  if (!ensureStateLoaded()) return false;
  auto previous = std::move(selectedCategory_);
  selectedCategory_ = requestedCategory;
  if (saveState()) return true;
  selectedCategory_.swap(previous);
  return false;
}

bool LaterReadingStore::setRubyEnabled(const bool enabled) {
  // A recent book can open directly after boot, without loading the catalog.
  if (!ensureStateLoaded()) return false;
  const bool previous = rubyEnabled_;
  rubyEnabled_ = enabled;
  if (saveState()) return true;
  rubyEnabled_ = previous;
  return false;
}

bool LaterReadingStore::ensureStateLoaded() {
  constexpr auto backup = "/later-reading/state.json.bak";
  if (!stateWritable_ || Storage.exists(backup)) {
    const auto liveFilter = filter_;
    const auto liveCategory = filtersPending_ ? selectedCategory_ : std::string();
    stateWritable_ = loadState();
    if (filtersPending_) {
      filter_ = liveFilter;
      selectedCategory_ = liveCategory;
    }
  }
  return stateWritable_ && !Storage.exists(backup);
}

bool LaterReadingStore::setTranslationEnglish(const bool enabled) {
  if (!ensureStateLoaded()) return false;
  const bool previous = translationEnglish_;
  translationEnglish_ = enabled;
  if (saveState()) return true;
  translationEnglish_ = previous;
  return false;
}

bool LaterReadingStore::toggleFavorite(const std::string& id) {
  if (!isSafeId(id)) return false;
  const std::string stableId = id;
  if (!ensureStateLoaded()) return false;
  const auto found = std::find(favorites_.begin(), favorites_.end(), stableId);
  const bool adding = found == favorites_.end();
  const auto index = found - favorites_.begin();
  std::string removed;
  if (adding) {
    if (favorites_.size() >= kMaxArticles) return false;
    favorites_.push_back(stableId);
  } else {
    removed = std::move(*found);
    favorites_.erase(found);
  }
  if (!saveState()) {
    if (adding)
      favorites_.pop_back();
    else
      favorites_.insert(favorites_.begin() + index, std::move(removed));
    LOG_ERR("LATER", "Failed to persist favorites");
    return false;
  }
  return true;
}

static bool readArticle(const std::string& path, JsonDocument& doc) {
  JsonDocument filter;
  for (const auto key : {"id", "schema_version", "category", "date", "title", "summary", "level"}) filter[key] = true;
  filter["paragraphs"][0]["sentences"][0]["segments"] = true;
  return readArticleJson(path, doc, filter);
}

bool LaterReadingStore::validateArticle(const JsonDocument& doc, const std::string& expectedId, ArticleSummary& summary,
                                        std::string& error) const {
  if (!doc.is<JsonObjectConst>()) {
    error = "文章 JSON 不是对象";
    return false;
  }
  const JsonObjectConst object = doc.as<JsonObjectConst>();
  const char* id = object["id"] | "";
  if (!isSafeId(id) || expectedId != id) {
    error = "文章 id 与索引不一致";
    return false;
  }
  const char* schema = object["schema_version"] | "";
  if (std::strncmp(schema, "1.", 2) != 0) {
    error = "文章 JSON 版本不受支持";
    return false;
  }
  const char* category = object["category"] | "";
  if (category[0] == '\0' || std::strlen(category) > 48 ||
      !std::all_of(category, category + std::strlen(category),
                   [](const unsigned char c) { return c >= 0x20 && c != 0x7f; })) {
    error = "文章分类无效";
    return false;
  }
  const char* date = object["date"] | "";
  if (!normalizeDate(date, summary.date)) {
    error = "文章日期无效";
    return false;
  }
  summary.title = articleTitle(object["title"], articleLocale());
  if (summary.title.empty() || summary.title.size() > 512) {
    error = "文章标题无效";
    return false;
  }
  const auto description = localized(object["summary"], articleLocale());
  const std::string_view level = object["level"] | "";
  for (JsonPairConst entry : object["summary"].as<JsonObjectConst>()) {
    if (strlen(entry.value() | "") > 2048) {
      error = "Article summary too long";
      return false;
    }
  }
  if (level.size() > 64) {
    error = "文章摘要或级别过长";
    return false;
  }
  summary.summary = description;
  summary.level = level;
  const JsonArrayConst paragraphs = object["paragraphs"].as<JsonArrayConst>();
  if (paragraphs.isNull() || paragraphs.size() == 0 || paragraphs.size() > 512) {
    error = "文章正文为空或过长";
    return false;
  }
  size_t segmentCount = 0;
  for (JsonVariantConst paragraph : paragraphs) {
    const JsonArrayConst sentences = paragraph["sentences"].as<JsonArrayConst>();
    if (sentences.isNull() || sentences.size() == 0) {
      error = "文章段落格式无效";
      return false;
    }
    for (JsonVariantConst sentence : sentences) {
      if (!validateSegments(sentence["segments"], true, segmentCount) || segmentCount > 50000) {
        error = "文章正文分段无效";
        return false;
      }
    }
  }
  summary.id = id;
  summary.path = "articles/" + summary.id + ".json";
  summary.category = category;
  return true;
}

bool LaterReadingStore::loadCatalog(std::string& error) {
  constexpr auto backup = "/later-reading/current.txt.bak";
  const bool hasCurrent = Storage.exists(kCurrentPath);
  const bool hasBackup = Storage.exists(backup);
  if (!hasCurrent && !hasBackup) {
    articles_.clear();
    categories_.clear();
    generation_.clear();
    return true;
  }
  LaterReadingStore candidate;
  candidate.config_ = config_;
  auto tryPointer = [&](const char* path, std::string& failure) {
    std::string pointer;
    if (!Storage.readFileToString("LATER", path, 128, pointer)) {
      failure = "cannot read pointer";
      return false;
    }
    const size_t end = pointer.find_last_not_of(" \r\n\t");
    if (end != std::string::npos) pointer.resize(end + 1);
    if (!isGenerationId(pointer)) {
      failure = "invalid pointer";
      return false;
    }
    LaterReadingStore attempt;
    attempt.config_ = config_;
    if (!attempt.readGeneration(pointer, failure)) return false;
    candidate.articles_.swap(attempt.articles_);
    candidate.categories_.swap(attempt.categories_);
    candidate.generation_ = pointer;
    return true;
  };

  std::string failure;
  // A surviving backup means replaceFile did not complete publication. Prefer
  // the last committed pointer even when the new pointer also looks valid.
  // Never discard either pointer merely because reading a generation failed:
  // an I/O error or temporary heap pressure can be retried later.
  if (hasBackup) {
    if (!tryPointer(backup, failure)) {
      // Preserve both files: a temporary read failure is not proof of corruption.
      // A valid current generation can still be used for offline reading.
      if (!hasCurrent || !tryPointer(kCurrentPath, failure)) {
        error = "无法读取稍后阅读版本，请重试";
        return false;
      }
      error = "版本备份无法读取，暂时使用当前版本；请检查存储";
    } else {
      error = restoreBackup(kCurrentPath, backup) ? "已从版本备份恢复" : "版本备份可读取，但无法恢复；请检查存储";
    }
  } else {
    if (!hasCurrent || !tryPointer(kCurrentPath, failure)) {
      error = "无法读取稍后阅读版本，请重试";
      return false;
    }
    error.clear();
  }
  articles_.swap(candidate.articles_);
  categories_.swap(candidate.categories_);
  generation_.swap(candidate.generation_);
  normalizeCategory();
  return true;
}

enum class IndexReadResult { Ok, OpenFailed, ParseFailed };

IndexReadResult readIndexJson(const std::string& path, JsonDocument& doc) {
  HalFile indexFile;
  bool opened = false;
  bool parsed = false;
  if (Storage.openFileForRead("LATER", path, indexFile) && indexFile.size() <= kMaxIndexBytes) {
    opened = true;
    struct IndexReader {
      HalFile& file;
      uint8_t buffer[256];
      int pos = 0;
      int count = 0;
      int read() {
        if (pos >= count) {
          count = file.read(buffer, sizeof(buffer));
          if (count <= 0) return -1;
          pos = 0;
        }
        return buffer[pos++];
      }
    } reader{indexFile, {}};
    parsed = !deserializeJson(doc, reader) && doc.is<JsonArrayConst>();
  }
  if (indexFile.isOpen()) indexFile.close();
  if (!opened) return IndexReadResult::OpenFailed;
  return parsed ? IndexReadResult::Ok : IndexReadResult::ParseFailed;
}

bool LaterReadingStore::readGeneration(const std::string& generation, std::string& error) {
  const std::string base = std::string(kRootPath) + "/generations/" + generation + "/";
  JsonDocument indexDoc;
  const auto indexStatus = readIndexJson(base + config_.indexPath(), indexDoc);
  if (indexStatus == IndexReadResult::OpenFailed) {
    error = "无法读取本地文章索引，请重新同步";
    generation_.clear();
    return false;
  }
  if (indexStatus == IndexReadResult::ParseFailed) {
    error = "本地文章索引损坏";
    generation_.clear();
    return false;
  }
  const JsonArrayConst paths = indexDoc.as<JsonArrayConst>();
  if (paths.size() > kMaxArticles) {
    error = "本地文章数量无效";
    generation_.clear();
    return false;
  }
  size_t budget = 48 * 1024;
  const size_t slots = paths.size() * sizeof(ArticleSummary);
  if (slots > budget || ESP.getMaxAllocHeap() < slots || ESP.getFreeHeap() < slots + 16384) {
    error = "文章目录内存不足";
    return false;
  }
  budget -= slots;
  articles_.reserve(paths.size());
  for (JsonVariantConst value : paths) {
    const char* pathValue = value.as<const char*>();
    std::string expectedId;
    if (!pathValue || !isValidArticlePath(pathValue, expectedId)) {
      error = "文章路径无效";
      return false;
    }
    if (std::any_of(articles_.begin(), articles_.end(),
                    [&expectedId](const ArticleSummary& article) { return article.id == expectedId; })) {
      error = "文章索引重复";
      return false;
    }
    ArticleAllocator allocator;
    JsonDocument articleDoc(&allocator);
    if (!readArticle(base + pathValue, articleDoc)) {
      error = "无法读取文章: " + expectedId;
      return false;
    }
    ArticleSummary summary;
    if (!validateArticle(articleDoc, expectedId, summary, error)) return false;
    const size_t bytes = summary.id.size() + summary.path.size() + summary.title.size() + summary.date.size() +
                         summary.summary.size() + summary.level.size() + 2 * summary.category.size() +
                         sizeof(std::string);
    if (bytes > budget) {
      error = "文章目录超过内存上限";
      return false;
    }
    budget -= bytes;
    articles_.push_back(std::move(summary));
  }
  for (const auto& article : articles_) {
    if (std::find(categories_.begin(), categories_.end(), article.category) == categories_.end()) {
      categories_.push_back(article.category);
    }
  }
  std::sort(categories_.begin(), categories_.end());
  return true;
}

void LaterReadingStore::normalizeCategory() {
  // The count is derived from the committed catalog, never a second commit record.
  lastSync_ = std::to_string(articles_.size());
  if (I18N.getLanguage() == Language::JA) lastSync_ += "件";
  if (I18N.getLanguage() == Language::ZH) lastSync_ += " 篇";
  if (selectedCategory_ != "all" &&
      std::find(categories_.begin(), categories_.end(), selectedCategory_) == categories_.end()) {
    selectedCategory_ = "all";
  }
}

bool LaterReadingStore::writeCurrent(const std::string& nextGeneration, std::string& error) {
  const std::string temp = std::string(kCurrentPath) + ".tmp";
  const String value(nextGeneration.c_str());
  if (value.length() != nextGeneration.size() || !Storage.writeFile(temp.c_str(), value) ||
      !Storage.replaceFile(temp.c_str(), kCurrentPath)) {
    Storage.remove(temp.c_str());
    error = "无法保存当前稍后阅读版本";
    return false;
  }
  return true;
}

bool LaterReadingStore::sync(const SyncProgress& progress, std::string& error, size_t* downloadedOut) {
  SyncLog log;
  struct SyncReport {
    SyncLog& log;
    LaterReadingStore& store;
    const char* phase = "startup";
    bool success = false;
    ~SyncReport() {
      size_t visible = 0;
      const auto category = store.selectedCategory();
      for (const auto& article : store.articles()) {
        if (category != "all" && !category.empty() && article.category != category) continue;
        if (store.filter() == Filter::Favorites && !store.isFavorite(article.id)) continue;
        ++visible;
      }
      if (store.filter() == Filter::Latest) visible = std::min(visible, static_cast<size_t>(kLatestCount));
      char line[160];
      snprintf(line, sizeof(line), "result=%s phase=%s total=%u pre_ui_visible=%u free=%u max_alloc=%u",
               success ? "success" : "failed", phase, static_cast<unsigned>(store.articles().size()),
               static_cast<unsigned>(visible), static_cast<unsigned>(ESP.getFreeHeap()),
               static_cast<unsigned>(ESP.getMaxAllocHeap()));
      log.line(line);
    }
  } report{log, *this};
  log.event("heap",
            "free=" + std::to_string(ESP.getFreeHeap()) + " max_alloc=" + std::to_string(ESP.getMaxAllocHeap()));
  if (downloadedOut) *downloadedOut = 0;
  error.clear();
  if (Storage.exists("/later-reading/current.txt.bak")) {
    error = "无法恢复稍后阅读版本，已禁止同步";
    return false;
  }
  report.phase = "configuration";
  if (!readConfig(error)) {
    log.event("result", "failed: configuration");
    return false;
  }
  if (ESP.getFreeHeap() < HttpDownloader::MIN_TLS_FREE_HEAP ||
      ESP.getMaxAllocHeap() < HttpDownloader::MIN_TLS_MAX_ALLOC) {
    error = "可用内存不足，未开始同步；旧文章已保留";
    return false;
  }
  if (!Storage.ensureDirectoryExists(kRootPath) || !Storage.ensureDirectoryExists(kGenerationsPath)) {
    error = "无法创建稍后阅读本地目录";
    return false;
  }

  char generationBuffer[64] = {};
  snprintf(generationBuffer, sizeof(generationBuffer), "g-%08lx-%08lx", static_cast<unsigned long>(millis()),
           static_cast<unsigned long>(esp_random()));
  const std::string nextGeneration = generationBuffer;
  const std::string base = std::string(kGenerationsPath) + "/" + nextGeneration;
  const std::string articlesDir = base + "/" + kArticlesPath;
  const std::string indexDest = base + "/" + config_.indexPath();
  auto fail = [&](const std::string& message) {
    if (!Storage.removeDir(base.c_str())) LOG_ERR("LATER", "Failed to remove staging generation");
    error = message + "；旧文章已保留";
    // Validation errors may contain article IDs; only log known fixed messages.
    const char* safeErrors[] = {
        "无法创建同步暂存目录",   "内存不足，无法下载索引", "索引读取失败",     "远端文章索引格式无效",
        "远端文章数量无效",       "远端索引包含不安全路径", "索引重复",         "内存不足，文章同步中止",
        "文章数量不一致",         "本地文章索引损坏",       "文章目录内存不足", "文章目录超过内存上限",
        "文章 JSON 版本不受支持", "文章正文为空或过长",     "文章正文分段无效"};
    bool logged = false;
    for (const char* safe : safeErrors) {
      if (message == safe) {
        log.event("error", safe);
        logged = true;
        break;
      }
    }
    if (!logged) log.line("error: transfer or validation failed (details redacted)");
    return false;
  };

  if (Storage.exists(base.c_str())) {
    error = "同步暂存目录冲突；旧文章已保留";
    return false;
  }
  if (!Storage.mkdir(base.c_str(), true) || !Storage.ensureDirectoryExists(articlesDir.c_str())) {
    fail("无法创建同步暂存目录");
    return false;
  }
  report.phase = "index download";
  log.line("network: opening index request (HTTPS; URL redacted)");
  if (progress) progress(0, 0, SyncStage::IndexDownload);
  if (ESP.getFreeHeap() < HttpDownloader::MIN_TLS_FREE_HEAP ||
      ESP.getMaxAllocHeap() < HttpDownloader::MIN_TLS_MAX_ALLOC) {
    fail("内存不足，无法下载索引");
    return false;
  }
  size_t total = 0;
  {
    SyncHttpSession session;
    if (!session.init()) {
      fail("内存不足，无法下载索引");
      return false;
    }
    const auto indexFetch = fetchJson(session, config_.articleUrl(config_.indexPath()), indexDest, kMaxIndexBytes);
    if (indexFetch.failure != FetchFailure::None) {
      log.event("http", "index failed: " + fetchFailureText(indexFetch));
      std::string failure = "索引下载失败：" + fetchFailureText(indexFetch);
      if (indexFetch.failure == FetchFailure::Tls || indexFetch.failure == FetchFailure::Memory ||
          indexFetch.failure == FetchFailure::Transfer) {
        char diagnostic[144];
        snprintf(diagnostic, sizeof(diagnostic), "连接诊断：状态=%d 空闲=%u 最大块=%u 设备时间=%lld", indexFetch.status,
                 indexFetch.freeHeap, indexFetch.maxAlloc, static_cast<long long>(indexFetch.epoch));
        log.line(diagnostic);
        failure += "；";
        failure += diagnostic;
      }
      return fail(failure);
    }
    log.line("http: index status=200");
    report.phase = "index validation";
    if (progress) progress(0, 0, SyncStage::IndexValidation);
    std::vector<std::string> articlePaths;
    {
      JsonDocument indexDoc;
      const auto indexStatus = readIndexJson(indexDest, indexDoc);
      if (indexStatus == IndexReadResult::OpenFailed) return fail("索引读取失败");
      if (indexStatus == IndexReadResult::ParseFailed) return fail("远端文章索引格式无效");
      const JsonArrayConst paths = indexDoc.as<JsonArrayConst>();
      if (paths.isNull() || paths.size() > kMaxArticles) return fail("远端文章数量无效");
      articlePaths.reserve(paths.size());
      for (JsonVariantConst item : paths) {
        const char* value = item.as<const char*>();
        std::string id;
        if (!value || !isValidArticlePath(value, id)) return fail("远端索引包含不安全路径");
        if (std::find(articlePaths.begin(), articlePaths.end(), value) != articlePaths.end()) return fail("索引重复");
        articlePaths.emplace_back(value);
      }
    }
    total = articlePaths.size();

    report.phase = "article download";
    for (size_t i = 0; i < total; ++i) {
      const auto& path = articlePaths[i];
      std::string expectedId;
      isValidArticlePath(path, expectedId);
      if (progress) progress(i + 1, total, SyncStage::ArticleDownload);
      if (ESP.getFreeHeap() < kMinArticleFreeHeap || ESP.getMaxAllocHeap() < kMinArticleMaxAlloc) {
        return fail("内存不足，文章同步中止");
      }
      const std::string articleDest = base + "/" + path;
      log.event("article", "request " + std::to_string(i + 1) + "/" + std::to_string(total) +
                               " free=" + std::to_string(ESP.getFreeHeap()) +
                               " max_alloc=" + std::to_string(ESP.getMaxAllocHeap()));
      const FetchResult articleFetch = fetchJson(session, config_.articleUrl(path), articleDest, kMaxArticleBytes);
      if (articleFetch.failure != FetchFailure::None) {
        log.event("article", "download failed: " + fetchFailureText(articleFetch));
        return fail("文章下载失败: " + expectedId + "（" + fetchFailureText(articleFetch) + "）");
      }
      log.line("article: downloaded; validation pending");
    }
    std::vector<std::string>().swap(articlePaths);
    session.close();
  }
  report.phase = "catalog validation";
  if (progress) progress(0, total, SyncStage::CatalogValidation);
  LaterReadingStore staged;
  staged.config_ = config_;
  if (!staged.readGeneration(nextGeneration, error)) return fail(error);
  if (staged.articles_.size() != total) return fail("文章数量不一致");
  log.event("validation", "all articles passed; total=" + std::to_string(total));
  report.phase = "publication";
  if (progress) progress(total, total, SyncStage::Publication);
  if (!writeCurrent(nextGeneration, error)) {
    log.event("result", "failed: pointer switch; old generation retained");
    return false;
  }
  generation_ = nextGeneration;
  articles_.swap(staged.articles_);
  categories_.swap(staged.categories_);
  const auto categoryBeforeNormalization = selectedCategory_;
  normalizeCategory();
  if (selectedCategory_ != categoryBeforeNormalization) filtersPending_ = true;
  // Unreferenced generations may still be recoverable after a failed catalog load.
  if (downloadedOut) *downloadedOut = total;
  report.success = true;
  report.phase = "complete";
  log.line("generation: published; previous retained");
  log.event("result", "success; total=" + std::to_string(articles_.size()));
  return true;
}

}  // namespace later
