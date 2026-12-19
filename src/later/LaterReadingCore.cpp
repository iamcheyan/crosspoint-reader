#include "LaterReadingCore.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace later {
namespace {

bool isRepoChar(const unsigned char c) { return std::isalnum(c) || c == '-' || c == '_' || c == '.'; }

bool isRefChar(const unsigned char c) { return std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '/'; }

std::string_view trim(std::string_view value) {
  while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front()))) value.remove_prefix(1);
  while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.remove_suffix(1);
  return value;
}

std::string unquote(std::string_view value) {
  if (value.size() >= 2 &&
      ((value.front() == '"' && value.back() == '"') || (value.front() == '\'' && value.back() == '\''))) {
    value.remove_prefix(1);
    value.remove_suffix(1);
  }
  return std::string(value);
}

bool parseGithubRepo(std::string_view value, RepoConfig& out, std::string& error) {
  constexpr std::string_view prefix = "https://github.com/";
  if (value.empty()) return true;
  if (!value.starts_with(prefix)) {
    error = "LATER_READING_REPO must be an https://github.com/ URL";
    return false;
  }
  value.remove_prefix(prefix.size());
  if (std::any_of(value.begin(), value.end(), [](const unsigned char c) {
        return std::isspace(c) || c == '@' || c == '?' || c == '#' || c == '\\' || c == ':' || c == '%';
      })) {
    error = "LATER_READING_REPO contains an unsafe character";
    return false;
  }
  while (value.ends_with('/')) value.remove_suffix(1);
  if (value.ends_with(".git")) value.remove_suffix(4);
  const size_t slash = value.find('/');
  if (slash == std::string_view::npos || slash == 0 || slash + 1 >= value.size() ||
      value.find('/', slash + 1) != std::string_view::npos) {
    error = "LATER_READING_REPO must name one GitHub owner and repository";
    return false;
  }
  const std::string_view owner = value.substr(0, slash);
  const std::string_view repo = value.substr(slash + 1);
  if (owner == "." || owner == ".." || repo == "." || repo == ".." || owner.size() > 64 || repo.size() > 100 ||
      !std::all_of(owner.begin(), owner.end(), isRepoChar) || !std::all_of(repo.begin(), repo.end(), isRepoChar)) {
    error = "LATER_READING_REPO has an invalid owner or repository name";
    return false;
  }
  out.owner = owner;
  out.repository = repo;
  return true;
}

bool parseRef(std::string_view value, std::string& out, std::string& error) {
  if (value.empty()) return true;
  if (value.size() > 80 || value.front() == '/' || value.back() == '/' || value.find("..") != std::string_view::npos ||
      !std::all_of(value.begin(), value.end(), isRefChar)) {
    error = "LATER_READING_REF is invalid";
    return false;
  }
  out = value;
  return true;
}

}  // namespace

std::string RepoConfig::rawBaseUrl() const {
  return "https://raw.githubusercontent.com/" + owner + "/" + repository + "/" + ref + "/";
}

std::string RepoConfig::indexPath() { return "articles/index.json"; }

std::string RepoConfig::articleUrl(const std::string& path) const { return rawBaseUrl() + path; }

bool parseRepoConfig(std::string_view env, RepoConfig& out, std::string& error) {
  if (env.size() > 8192 || env.find('\0') != std::string_view::npos) {
    error = "later-reading configuration is too large or invalid";
    return false;
  }
  out.owner = "iamcheyan";
  out.repository = "japanese-daily-reading";
  out.ref = kDefaultRef;
  std::string_view repoValue;
  std::string_view refValue;
  while (!env.empty()) {
    const size_t newline = env.find('\n');
    std::string_view line = env.substr(0, newline);
    env = newline == std::string_view::npos ? std::string_view{} : env.substr(newline + 1);
    line = trim(line);
    if (line.empty() || line.front() == '#') continue;
    const size_t equals = line.find('=');
    if (equals == std::string_view::npos) continue;
    const std::string_view key = trim(line.substr(0, equals));
    const std::string_view value = trim(line.substr(equals + 1));
    if (key == "LATER_READING_REPO") repoValue = value;
    if (key == "LATER_READING_REF") refValue = value;
  }
  const std::string repo = unquote(repoValue);
  const std::string ref = unquote(refValue);
  return parseGithubRepo(repo, out, error) && parseRef(ref, out.ref, error);
}

bool isSafeId(std::string_view id) {
  if (id.empty() || id.size() > kMaxIdBytes || id.front() == '.' || id.back() == '.') return false;
  return std::all_of(id.begin(), id.end(),
                     [](const unsigned char c) { return std::isalnum(c) || c == '-' || c == '_'; });
}

bool isValidArticlePath(std::string_view path, std::string& id) {
  constexpr std::string_view prefix = "articles/";
  constexpr std::string_view suffix = ".json";
  if (!path.starts_with(prefix) || !path.ends_with(suffix) || path.size() <= prefix.size() + suffix.size())
    return false;
  const std::string_view slug = path.substr(prefix.size(), path.size() - prefix.size() - suffix.size());
  if (slug == "index" || !isSafeId(slug)) return false;
  id = slug;
  return true;
}

bool normalizeDate(std::string_view text, std::string& out) {
  if (text.size() != 10 || text[4] != '-' || text[7] != '-') return false;
  for (size_t i = 0; i < text.size(); ++i) {
    if (i == 4 || i == 7) continue;
    if (text[i] < '0' || text[i] > '9') return false;
  }
  const int month = (text[5] - '0') * 10 + (text[6] - '0');
  const int day = (text[8] - '0') * 10 + (text[9] - '0');
  if (month < 1 || month > 12 || day < 1 || day > 31) return false;
  out = text;
  return true;
}

std::string categoryLabel(std::string_view category) { return category.empty() ? "unknown" : std::string(category); }

std::vector<size_t> filterArticleIndexes(const std::vector<ArticleSummary>& articles,
                                         const std::vector<std::string>& favorites, const Filter filter,
                                         const std::string_view category, const std::string_view resumeId) {
  size_t resumeIndex = articles.size();
  std::vector<size_t> indexes;
  indexes.reserve(articles.size());
  for (size_t i = 0; i < articles.size(); ++i) {
    const auto& article = articles[i];
    if (!resumeId.empty() && article.id == resumeId) resumeIndex = i;
    if (!category.empty() && category != "all" && article.category != category) continue;
    if (filter == Filter::Favorites && std::find(favorites.begin(), favorites.end(), article.id) == favorites.end()) {
      continue;
    }
    indexes.push_back(i);
  }
  std::sort(indexes.begin(), indexes.end(), [&articles](const size_t left, const size_t right) {
    const auto& a = articles[left];
    const auto& b = articles[right];
    if (a.date != b.date) return a.date > b.date;
    return a.id < b.id;
  });
  if (filter == Filter::Latest && indexes.size() > kLatestCount) indexes.resize(kLatestCount);
  // Keep the recent article accessible without changing the saved filters.
  if (resumeIndex < articles.size() && std::find(indexes.begin(), indexes.end(), resumeIndex) == indexes.end()) {
    indexes.push_back(resumeIndex);
  }
  return indexes;
}

std::string translationForLanguage(const std::string_view code) {
  if (code == "ZH") return "zh-Hans";
  if (code == "JA") return "ja";
  return "en";
}

}  // namespace later
