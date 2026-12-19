#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace later {

constexpr const char* kRootPath = "/later-reading";
constexpr const char* kDefaultRepoUrl = "https://github.com/iamcheyan/japanese-daily-reading";
constexpr const char* kDefaultRef = "main";
constexpr size_t kMaxIndexBytes = 32 * 1024;
constexpr size_t kMaxArticleBytes = 160 * 1024;
constexpr size_t kMaxArticles = 128;
constexpr size_t kMaxIdBytes = 64;

struct RepoConfig {
  std::string owner;
  std::string repository;
  std::string ref;
  std::string rawBaseUrl() const;
  static std::string indexPath();
  std::string articleUrl(const std::string& path) const;
};

// Reads only LATER_READING_REPO and LATER_READING_REF from a dotenv-style file.
// An absent/empty value uses the public defaults; malformed values fail.
bool parseRepoConfig(std::string_view env, RepoConfig& out, std::string& error);
bool isValidArticlePath(std::string_view path, std::string& id);
bool isSafeId(std::string_view id);
bool normalizeDate(std::string_view text, std::string& out);
std::string categoryLabel(std::string_view category);

struct ArticleSummary {
  std::string id;
  std::string path;
  std::string title;
  std::string date;
  std::string category;
  std::string summary;
  std::string level;
};

enum class Filter : uint8_t { All = 0, Favorites = 1, Latest = 2 };
constexpr uint8_t kLatestCount = 10;

// Returns indexes into `articles`, sorted newest first. Favorites need matching ids.
std::vector<size_t> filterArticleIndexes(const std::vector<ArticleSummary>& articles,
                                         const std::vector<std::string>& favorites, Filter filter,
                                         std::string_view category, std::string_view resumeId = {});

template <typename Output>
void appendHtmlEscaped(Output& out, std::string_view text) {
  for (const char c : text) {
    switch (c) {
      case '&':
        out += "&amp;";
        break;
      case '<':
        out += "&lt;";
        break;
      case '>':
        out += "&gt;";
        break;
      case '"':
        out += "&quot;";
        break;
      default:
        out += c;
        break;
    }
  }
}

template <typename Output>
void appendRenderedText(Output& out, std::string_view text, std::string_view reading, bool showRuby) {
  if (!showRuby || reading.empty()) {
    appendHtmlEscaped(out, text);
    return;
  }
  out += "<ruby>";
  appendHtmlEscaped(out, text);
  out += "<rt>";
  appendHtmlEscaped(out, reading);
  out += "</rt></ruby>";
}
std::string translationForLanguage(std::string_view code);

}  // namespace later
