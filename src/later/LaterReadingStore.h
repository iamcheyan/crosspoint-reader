#pragma once

#include <ArduinoJson.h>

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include "LaterReadingCore.h"

namespace later {

struct ArticleUi {
  int articleIndex = -1;
  std::string label;
  std::string subtitle;
};

class LaterReadingStore {
 public:
  static LaterReadingStore& getInstance() {
    static LaterReadingStore store;
    return store;
  }
  // All network sessions are closed before CatalogValidation is emitted, so
  // UI progress callbacks may safely tear down Wi-Fi at that stage.
  enum class SyncStage { IndexDownload, IndexValidation, ArticleDownload, CatalogValidation, Publication };
  using SyncProgress = std::function<void(size_t current, size_t total, SyncStage stage)>;

  bool load(std::string& error);
  void releaseCatalog();
  bool sync(const SyncProgress& progress, std::string& error, size_t* downloadedOut = nullptr);

  const RepoConfig& config() const { return config_; }
  const std::vector<ArticleSummary>& articles() const { return articles_; }
  const std::vector<std::string>& favorites() const { return favorites_; }
  const std::vector<std::string>& categories() const { return categories_; }
  const std::string& generation() const { return generation_; }
  const std::string& lastSync() const { return lastSync_; }

  Filter filter() const { return filter_; }
  std::string selectedCategory() const { return selectedCategory_; }
  bool rubyEnabled() const { return rubyEnabled_; }
  const char* translationLanguage() const { return translationEnglish_ ? "en" : "zh-Hans"; }
  bool ensureStateLoaded();
  bool stateLoaded() const { return stateWritable_; }
  bool filtersPending() const { return filtersPending_; }
  bool hasData() const { return !articles_.empty(); }
  bool isFavorite(const std::string& id) const;

  bool setFilter(Filter filter);
  // Reset the live view even if the SD settings cannot be written.
  bool resetFiltersForSync();
  bool setSelectedCategory(const std::string& category);
  bool setRubyEnabled(bool enabled);
  bool setTranslationEnglish(bool enabled);
  bool toggleFavorite(const std::string& id);
  std::string sourceJsonPath(const ArticleSummary& article) const;

 private:
  bool readConfig(std::string& error);
  bool loadState();
  bool saveState();
  bool loadCatalog(std::string& error);
  bool readGeneration(const std::string& generation, std::string& error);
  void normalizeCategory();
  bool validateArticle(const JsonDocument& doc, const std::string& expectedId, ArticleSummary& summary,
                       std::string& error) const;
  bool writeCurrent(const std::string& generation, std::string& error);

  RepoConfig config_;
  std::vector<ArticleSummary> articles_;
  std::vector<std::string> favorites_;
  std::vector<std::string> categories_;
  std::string generation_;
  std::string lastSync_;
  std::string selectedCategory_;
  Filter filter_ = Filter::All;
  bool rubyEnabled_ = false;
  bool translationEnglish_ = false;
  bool stateWritable_ = false;
  bool filtersPending_ = false;
};

}  // namespace later

#define LATER_READING later::LaterReadingStore::getInstance()
