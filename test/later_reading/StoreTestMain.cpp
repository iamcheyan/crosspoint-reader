#include <Arduino.h>
#include <HalStorage.h>
#include <RecentBooksStore.h>

#include <algorithm>
#include <cassert>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "later/LaterReadingLocale.h"
#include "later/LaterReadingProgress.h"
#include "later/LaterReadingStore.h"
#include "later/LaterReadingSyncLog.h"

namespace {

std::string readSource(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
}

void writeSource(const std::filesystem::path& path, const std::string& content) {
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  output << content;
}

bool hasMillisecondTimestamp(const std::string& line) {
  return line.size() >= 27 && line[0] == '[' && std::all_of(line.begin() + 1, line.begin() + 5, ::isdigit) &&
         line[5] == '-' && std::all_of(line.begin() + 6, line.begin() + 8, ::isdigit) && line[8] == '-' &&
         std::all_of(line.begin() + 9, line.begin() + 11, ::isdigit) && line[11] == 'T' &&
         std::all_of(line.begin() + 12, line.begin() + 14, ::isdigit) && line[14] == ':' &&
         std::all_of(line.begin() + 15, line.begin() + 17, ::isdigit) && line[17] == ':' &&
         std::all_of(line.begin() + 18, line.begin() + 20, ::isdigit) && line[20] == '.' &&
         std::all_of(line.begin() + 21, line.begin() + 24, ::isdigit) && line[24] == 'Z' && line[25] == ']' &&
         line[26] == ' ';
}

bool everyLineHasTimestamp(const std::string& text) {
  size_t start = 0;
  while (start < text.size()) {
    const size_t end = text.find('\n', start);
    const size_t lineEnd = end == std::string::npos ? text.size() : end;
    if (!hasMillisecondTimestamp(text.substr(start, lineEnd - start))) return false;
    start = end == std::string::npos ? text.size() : end + 1;
  }
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  setenv("LATER_TEST_ROOT", argv[1], 1);
  setenv("LATER_TEST_SOURCE", argv[2], 1);
  const std::string plain = "/later-reading/generations/g-1/articles/books/sample-body.epub";
  const std::string ruby = "/later-reading/generations/g-2/articles/books/sample-body-ruby.epub";
  uint8_t position[10] = {0, 0, 3, 0, 8, 0, 42, 1};
  uint8_t restored[10] = {};
  assert(!later::loadProgress(plain, restored));
  assert(later::progressDir(plain) == later::progressDir(ruby));
  assert(later::saveProgress(plain, position));
  assert(later::loadProgress(ruby, restored) && restored[6] == 42 && restored[7] == 1);
  assert(!later::loadProgress("/later-reading/generations/g-2/articles/books/sample-grammar.epub", restored));
  assert(!later::loadProgress("/books/sample-body.epub", restored));
  assert(!later::loadProgress("/later-reading/generations/g-2/articles/books/../sample-body.epub", restored));
  position[6] = 17;
  setenv("FAIL_REPLACE", "progress.bin", 1);
  assert(!later::saveProgress(ruby, position));
  assert(later::loadProgress(plain, restored) && restored[6] == 42);
  unsetenv("FAIL_REPLACE");
  const auto progress = laterTestPath(later::progressDir(plain) + "/progress.bin");
  std::filesystem::rename(progress, progress.string() + ".bak");
  writeSource(progress, "partial");
  assert(later::loadProgress(ruby, restored) && restored[6] == 42);
  assert(std::filesystem::file_size(progress) == 10);
  assert(later::saveProgress(ruby, position));
  assert(later::loadProgress(plain, restored) && restored[6] == 17);
  std::filesystem::resize_file(laterTestPath(later::progressDir(plain) + "/progress.bin"), 6);
  assert(!later::loadProgress(ruby, restored));
  const std::filesystem::path sourceRoot = argv[2];

  auto& store = later::LaterReadingStore::getInstance();
  std::string error;
  if (!store.load(error)) {
    std::cerr << "initial load: " << error << "\n";
    return 1;
  }
  assert(store.articles().empty());
  size_t downloaded = 0;
  writeSource(laterTestPath(later::kSyncLogPath), "old log\n");
  later::beginSyncLog();
  later::syncLogLine("wifi: connection failed");
  later::syncLogLine("wifi: connected");
  std::vector<later::LaterReadingStore::SyncStage> stages;
  if (!store.sync([&](size_t, size_t, later::LaterReadingStore::SyncStage stage) { stages.push_back(stage); }, error,
                  &downloaded)) {
    std::cerr << "initial sync: " << error << "\n";
    return 1;
  }
  assert(downloaded == 2);
  using Stage = later::LaterReadingStore::SyncStage;
  assert((stages == std::vector<Stage>{Stage::IndexDownload, Stage::IndexValidation, Stage::ArticleDownload,
                                       Stage::ArticleDownload, Stage::CatalogValidation, Stage::Publication}));
  const auto initialLog = readSource(laterTestPath(later::kSyncLogPath));
  assert(everyLineHasTimestamp(initialLog));
  assert(initialLog.find("sync begin") != std::string::npos);
  assert(initialLog.find("wifi: start") != std::string::npos);
  assert(initialLog.find("wifi: connection failed") != std::string::npos);
  assert(initialLog.find("wifi: connected") != std::string::npos);
  assert(initialLog.find("result=success") != std::string::npos);
  later::beginSyncLog();
  later::syncLogLine("wifi: cancelled");
  later::syncLogLine("result=cancelled phase=wifi");
  const auto cancelledLog = readSource(laterTestPath(later::kSyncLogPath));
  assert(everyLineHasTimestamp(cancelledLog));
  assert(cancelledLog.find("sync begin") != std::string::npos);
  assert(cancelledLog.find("wifi: start") != std::string::npos);
  assert(cancelledLog.find("wifi: cancelled") != std::string::npos);
  assert(cancelledLog.find("result=cancelled phase=wifi") != std::string::npos);
  later::beginSyncLog();
  std::filesystem::remove(laterTestPath(later::kSyncLogPath));
  std::filesystem::create_directory(laterTestPath(later::kSyncLogPath));
  later::beginSyncLog();
  later::syncLogLine("wifi: connected");
  assert(store.sync(nullptr, error));
  std::filesystem::remove(laterTestPath(later::kSyncLogPath));
  later::beginSyncLog();
  assert(store.articles().size() == 2);
  const std::string firstGeneration = store.generation();
  assert(store.articles()[0].summary.empty());
  assert(store.articles()[1].title == "朝の散歩" && store.articles()[1].summary == "朝の話");
  assert(store.lastSync() == "2件");
  assert(!firstGeneration.empty());
  const std::string firstJson = laterTestPath(store.sourceJsonPath(store.articles().front())).string();
  assert(readSource(firstJson).find("Old title") != std::string::npos);
  const std::string originalJson = readSource(firstJson);
  const std::string prefix(510, 'x');
  auto longJson = originalJson;
  longJson.replace(longJson.find("Old title"), 9, prefix + "朝");
  writeSource(firstJson, longJson);
  assert(store.load(error) && store.articles().size() == 2);
  assert(store.articles().front().title == prefix);
  writeSource(firstJson, originalJson);
  assert(store.load(error));
  JsonDocument title;
  title["translations"]["en"] = prefix + "朝";
  title["segments"][0]["text"] = prefix;
  title["segments"][1]["text"] = "a朝";
  title["segments"][2]["text"] = "z";
  assert(later::articleTitle(title.as<JsonVariantConst>(), "en") == prefix);
  assert(later::articleTitle(title.as<JsonVariantConst>(), "ja") == prefix + "a");
  assert(!store.rubyEnabled());
  assert(std::string(store.translationLanguage()) == "zh-Hans");
  assert(store.setTranslationEnglish(true));
  assert(store.toggleFavorite("sample"));
  store.setRubyEnabled(true);
  store.setFilter(later::Filter::Favorites);
  store.setSelectedCategory("news");

  if (!store.load(error)) {
    std::cerr << "reload: " << error << "\n";
    return 1;
  }
  assert(store.rubyEnabled());
  assert(std::string(store.translationLanguage()) == "en");
  assert(store.setTranslationEnglish(false));
  assert(std::string(store.translationLanguage()) == "zh-Hans");
  assert(store.filter() == later::Filter::Favorites);
  assert(store.selectedCategory() == "news");
  assert(store.favorites().size() == 1 && store.favorites()[0] == "sample");
  assert(store.articles().size() == 2);
  assert(later::filterArticleIndexes(store.articles(), {}, later::Filter::All, "all").size() == 2);

  const std::string articlePath = "articles/sample.json";
  std::string changed = readSource(sourceRoot / articlePath);
  const size_t titlePos = changed.find("Old title");
  assert(titlePos != std::string::npos);
  changed.replace(titlePos, 9, "New title");
  auto oversized = changed;
  oversized.replace(oversized.find("摘要"), std::string("摘要").size(), std::string(2049, 's'));
  writeSource(sourceRoot / articlePath, oversized);
  assert(!store.sync(nullptr, error) && store.generation() == firstGeneration);
  writeSource(sourceRoot / articlePath, changed);

  setenv("LATER_TEST_FAIL", "second.json", 1);
  downloaded = 99;
  assert(!store.sync(nullptr, error, &downloaded));
  assert(downloaded == 0);
  assert(store.generation() == firstGeneration);
  assert(store.articles().size() == 2 && store.articles()[0].title == "Old title");
  assert(readSource(firstJson).find("Old title") != std::string::npos);
  const auto failedLog = readSource(laterTestPath("/later-reading-sync.log"));
  assert(failedLog.find("result=failed") != std::string::npos &&
         failedLog.find("total=2 pre_ui_visible=1") != std::string::npos);
  assert(failedLog.find("second") == std::string::npos && failedLog.find("https://") == std::string::npos);

  unsetenv("LATER_TEST_FAIL");
  assert(store.sync(nullptr, error, &downloaded));
  assert(downloaded == 2);
  assert(store.generation() != firstGeneration);
  assert(store.articles().size() == 2);
  const std::string secondGeneration = store.generation();
  const std::string secondJson = laterTestPath(store.sourceJsonPath(store.articles().front())).string();
  assert(readSource(secondJson).find("New title") != std::string::npos);
  assert(std::filesystem::exists(std::filesystem::path(argv[1]) / "later-reading/generations" / firstGeneration));
  const auto logPath = laterTestPath("/later-reading-sync.log");
  const auto log = readSource(logPath);
  assert(log.find("result=success") != std::string::npos && log.find("total=2 pre_ui_visible=1") != std::string::npos);
  assert(log.find("sample") == std::string::npos && log.find("https://") == std::string::npos);
  assert(log.find("\\n") == std::string::npos);
  const auto pointer = laterTestPath("/later-reading/current.txt");
  writeSource(pointer.string() + ".bak", "corrupt!");
  assert(store.load(error) && store.generation() == secondGeneration);
  assert(std::filesystem::exists(pointer.string() + ".bak") && readSource(pointer) == secondGeneration);
  assert(!store.sync(nullptr, error));
  assert(readSource(pointer) == secondGeneration && readSource(pointer.string() + ".bak") == "corrupt!");
  std::filesystem::remove(pointer.string() + ".bak");
  writeSource(pointer.string() + ".bak", firstGeneration);
  assert(store.load(error) && store.generation() == firstGeneration);
  assert(readSource(pointer) == firstGeneration && !std::filesystem::exists(pointer.string() + ".bak"));
  writeSource(pointer, secondGeneration);
  writeSource(pointer.string() + ".bak", firstGeneration);
  writeSource(pointer, "invalid!");
  assert(store.load(error) && store.generation() == firstGeneration);
  assert(readSource(pointer) == firstGeneration && !std::filesystem::exists(pointer.string() + ".bak"));
  writeSource(pointer, secondGeneration);
  assert(store.load(error) && store.generation() == secondGeneration);
  // A partially read current catalog must not contaminate backup validation.
  const auto secondArticle = std::filesystem::path(secondJson).parent_path() / "second.json";
  const auto secondArticleContent = readSource(secondArticle);
  writeSource(secondArticle, "{");
  writeSource(pointer.string() + ".bak", firstGeneration);
  assert(store.load(error) && store.generation() == firstGeneration);
  assert(store.articles().size() == 2 && store.articles()[0].title == "Old title");
  writeSource(secondArticle, secondArticleContent);
  writeSource(pointer, secondGeneration);
  assert(store.load(error) && store.generation() == secondGeneration);

  later::LaterReadingStore cold;
  assert(cold.setRubyEnabled(false) && cold.isFavorite("sample"));
  assert(cold.selectedCategory() == "news" && cold.filter() == later::Filter::Favorites);
  assert(cold.setRubyEnabled(true));
  std::string state = readSource(std::filesystem::path(argv[1]) / "later-reading/state.json");
  assert(state.find("\"ruby\":true") != std::string::npos);
  assert(state.find("\"filter\":1") != std::string::npos);

  const auto root = laterTestPath("/later-reading");
  const auto settings = root / "state.json";
  const auto current = root / "current.txt";
  setenv("FAIL_REPLACE", "state.json", 1);
  assert(!store.toggleFavorite("sample") && store.isFavorite("sample"));
  assert(!store.toggleFavorite("second") && !store.isFavorite("second"));
  store.setRubyEnabled(false);
  store.setFilter(later::Filter::All);
  store.setSelectedCategory("all");
  assert(store.rubyEnabled() && store.filter() == later::Filter::Favorites && store.selectedCategory() == "news");
  setenv("FAIL_REPLACE", "current.txt", 1);
  assert(!store.sync(nullptr, error) && store.generation() == secondGeneration);
  assert(readSource(current) == secondGeneration && readSource(settings) == state);
  unsetenv("FAIL_REPLACE");
  std::filesystem::rename(current, root / "current.txt.bak");
  std::filesystem::rename(settings, root / "state.json.bak");
  writeSource(settings, "{");
  setenv("READ_ONLY", "1", 1);
  later::LaterReadingStore offline;
  assert(offline.load(error) && offline.generation() == secondGeneration && offline.articles().size() == 2);
  assert(offline.isFavorite("sample") && offline.rubyEnabled() && !offline.toggleFavorite("sample"));
  assert(!offline.sync(nullptr, error));
  unsetenv("READ_ONLY");
  assert(offline.setTranslationEnglish(true));  // Retry the validated backup once storage becomes writable.
  assert(offline.isFavorite("sample") && offline.rubyEnabled());
  assert(store.load(error) && store.generation() == secondGeneration && store.isFavorite("sample"));
  writeSource(settings, "{}");
  assert(!store.load(error) && store.isFavorite("sample"));
  assert(!store.toggleFavorite("sample") && readSource(settings) == "{}");
  writeSource(settings, state);
  writeSource(secondJson, "{");
  assert(!store.load(error) && store.articles().size() == 2);
  writeSource(std::filesystem::path(secondJson).parent_path() / "index.json", "[");
  assert(!store.load(error));
  const auto orphan = root / "generations/g-00000000-00000000";
  const auto unrelated = root / "generations/g-user";
  std::filesystem::create_directory(orphan);
  std::filesystem::create_directory(unrelated);
  assert(store.sync(nullptr, error) && store.articles().size() == 2);
  assert(std::filesystem::exists(orphan) && std::filesystem::exists(unrelated));
  assert(std::filesystem::exists(root / "generations" / secondGeneration));
  const auto pinned = store.generation();
  RECENT_BOOKS.books.push_back({"/later-reading/generations/" + pinned + "/articles/books/sample-body.epub"});
  assert(store.sync(nullptr, error) && std::filesystem::exists(root / "generations" / pinned));
  RECENT_BOOKS.books.clear();
  assert(store.sync(nullptr, error) && std::filesystem::exists(root / "generations" / pinned));
  assert(std::filesystem::exists(orphan) && std::filesystem::exists(root / "generations" / secondGeneration));

  const auto remoteIndex = sourceRoot / "articles/index.json";
  const auto originalIndex = readSource(remoteIndex);
  const auto previousGeneration = store.generation();
  const auto previousArticle = laterTestPath(store.sourceJsonPath(store.articles().front()));
  const auto previousArticleContent = readSource(previousArticle);
  for (const auto* invalid :
       {"[", "{}", "null", "[123]", "[\"../unsafe.json\"]", "[\"articles/sample.json\",\"articles/sample.json\"]"}) {
    writeSource(remoteIndex, invalid);
    downloaded = 99;
    assert(!store.sync(nullptr, error, &downloaded));
    assert(downloaded == 0 && store.generation() == previousGeneration && store.articles().size() == 2);
    assert(readSource(current) == previousGeneration && readSource(previousArticle) == previousArticleContent);
  }
  writeSource(remoteIndex, " [ ] \n");
  downloaded = 99;
  stages.clear();
  assert(store.sync([&](size_t, size_t, Stage stage) { stages.push_back(stage); }, error, &downloaded));
  assert(downloaded == 0 && store.generation() != previousGeneration && store.articles().empty());
  assert((stages == std::vector<Stage>{Stage::IndexDownload, Stage::IndexValidation, Stage::CatalogValidation,
                                       Stage::Publication}));
  assert(readSource(previousArticle) == previousArticleContent && store.isFavorite("sample"));
  const auto emptyGeneration = store.generation();
  later::LaterReadingStore emptyReload;
  assert(emptyReload.load(error) && emptyReload.generation() == emptyGeneration && emptyReload.articles().empty());
  assert(emptyReload.isFavorite("sample") && readSource(previousArticle) == previousArticleContent);

  // Exercise both directions: an empty catalog is a valid committed backup too.
  for (const bool oldEmpty : {false, true}) {
    const auto& oldGeneration = oldEmpty ? emptyGeneration : previousGeneration;
    const auto& newGeneration = oldEmpty ? previousGeneration : emptyGeneration;
    for (const std::string stage : {"before-backup", "after-backup", "after-replace", "complete"}) {
      const auto backup = std::filesystem::path(current.string() + ".bak");
      const auto temp = std::filesystem::path(current.string() + ".tmp");
      std::filesystem::remove(backup);
      writeSource(current, oldGeneration);
      writeSource(temp, newGeneration);
      setenv("LATER_REPLACE_INTERRUPT", stage.c_str(), 1);
      assert(Storage.replaceFile("/later-reading/current.txt.tmp", "/later-reading/current.txt") ==
             (stage == "complete"));
      unsetenv("LATER_REPLACE_INTERRUPT");
      assert(std::filesystem::exists(backup) == (stage == "after-backup" || stage == "after-replace"));
      assert(std::filesystem::exists(current) == (stage != "after-backup"));
      if (stage == "after-replace") assert(readSource(current) == newGeneration);
      if (std::filesystem::exists(backup)) assert(readSource(backup) == oldGeneration);
      later::LaterReadingStore interrupted;
      const bool committed = stage == "complete";
      assert(interrupted.load(error));
      assert(interrupted.generation() == (committed ? newGeneration : oldGeneration));
      assert(interrupted.articles().size() == ((committed ? !oldEmpty : oldEmpty) ? 0u : 2u));
      assert(readSource(current) == interrupted.generation() && !std::filesystem::exists(backup));
      assert(readSource(previousArticle) == previousArticleContent);
      std::filesystem::remove(temp);
    }
  }
  writeSource(current, emptyGeneration);
  writeSource(remoteIndex, originalIndex);
  assert(store.sync(nullptr, error) && store.articles().size() == 2);
  const auto recovered = store.generation();

  // A successful UI reset preserves favorites and remains visible when settings cannot be saved.
  assert(store.setFilter(later::Filter::Favorites));
  assert(store.setSelectedCategory("news"));
  setenv("FAIL_REPLACE", "state.json", 1);
  assert(!store.resetFiltersForSync());
  assert(store.filter() == later::Filter::All && store.selectedCategory() == "all" && store.isFavorite("sample"));
  assert(later::filterArticleIndexes(store.articles(), store.favorites(), store.filter(), store.selectedCategory())
             .size() == 2);
  assert(!store.resetFiltersForSync());  // Still pending even though the live view is already All.
  assert(store.load(error));
  assert(store.filter() == later::Filter::All && store.selectedCategory() == "all");
  unsetenv("FAIL_REPLACE");
  assert(store.resetFiltersForSync() && store.load(error));
  assert(store.filter() == later::Filter::All && store.selectedCategory() == "all" && store.isFavorite("sample"));

  // Invalid remote config must not hide the old offline catalog.
  writeSource(std::filesystem::path(argv[1]) / ".env", "LATER_READING_REPO=http://bad.example/repo\n");
  assert(!store.load(error));
  assert(store.generation() == recovered);
  assert(!store.sync(nullptr, error));
  assert(store.articles().size() == 2);
  std::cout << "LaterReading Store sync/persistence: OK\n";
  return 0;
}
