#pragma once

#include "LaterReadingCore.h"
#include "activities/reader/ProgressFile.h"

namespace later {
struct ArticlePath {
  std::string_view id;
  std::string_view progressKey;
};

inline ArticlePath parseArticlePath(std::string_view path) {
  constexpr std::string_view root = "/later-reading/generations/";
  if (!path.starts_with(root) || !path.ends_with(".epub")) return {};
  path.remove_prefix(root.size());
  // The cache version changes the reader's layout cache, never the progress key.
  const std::string_view books =
      path.find("/articles/books-v2/") != path.npos ? "/articles/books-v2/" : "/articles/books/";
  const auto split = path.find(books);
  if (split == path.npos || !path.starts_with("g-") || !isSafeId(path.substr(0, split))) return {};
  path.remove_prefix(split + books.size());
  path.remove_suffix(5);
  if (path.ends_with("-body-ruby")) path.remove_suffix(5);
  const auto key = path;
  for (std::string_view language : {"-zh-Hans", "-ja", "-en"}) {
    if (path.ends_with(language)) {
      path.remove_suffix(language.size());
      break;
    }
  }
  for (std::string_view suffix : {"-body", "-translation", "-vocabulary", "-grammar"}) {
    if (path.ends_with(suffix) && isSafeId(path.substr(0, path.size() - suffix.size()))) {
      return {path.substr(0, path.size() - suffix.size()), key};
    }
  }
  return {};
}

// Keep layout caches separate. Only the single-spine reading position is portable.
inline std::string progressDir(std::string_view path) {
  const auto key = parseArticlePath(path).progressKey;
  if (key.empty()) return {};
  return std::string("/later-reading/progress/").append(key);
}

inline bool loadProgress(std::string_view path, uint8_t (&data)[10]) {
  const auto dir = progressDir(path);
  if (dir.empty()) return false;
  const auto dest = dir + "/progress.bin";
  const auto backup = dest + ".bak";
  const bool recover = Storage.exists(backup.c_str());
  HalFile file;
  if (!Storage.openFileForRead("LATER", recover ? backup : dest, file) || file.size() != sizeof(data) ||
      file.read(data, sizeof(data)) != sizeof(data) || data[0] || data[1] || !file.close())
    return false;
  // replaceFile commits by removing the backup. Keep it readable even on a read-only card.
  if (recover && (!Storage.exists(dest.c_str()) || Storage.remove(dest.c_str()))) {
    Storage.rename(backup.c_str(), dest.c_str());
  }
  return true;
}

// Before shared progress, each edition stored its own position under the old EPUB identity.
// Return the original length: older records have no text offset, not an offset of zero.
template <typename ResolveCache>
int loadLegacyProgress(std::string_view path, uint8_t (&data)[10], ResolveCache resolveCache) {
  constexpr std::string_view version = "/articles/books-v2/";
  const auto split = path.find(version);
  if (split == path.npos || parseArticlePath(path).id.empty()) return 0;
  std::string legacy(path);
  legacy.replace(split, version.size(), "/articles/books/");
  if (!Storage.exists(legacy.c_str())) return 0;

  HalFile file;
  if (!Storage.openFileForRead("LATER", resolveCache(legacy) + "/progress.bin", file)) return 0;
  const auto size = file.size();
  if (size != 4 && size != 6 && size != 10) return 0;
  if (file.read(data, size) != static_cast<int>(size) || data[0] || data[1] || !file.close()) return 0;
  return static_cast<int>(size);
}

inline bool saveProgress(std::string_view path, const uint8_t (&data)[10]) {
  const auto dir = progressDir(path);
  if (dir.empty() || data[0] || data[1]) return false;
  if (!Storage.exists(dir.c_str()) && !Storage.mkdir(dir.c_str(), true)) return false;
  const auto dest = dir + "/progress.bin";
  const auto temp = dest + ".tmp";
  HalFile file;
  if (!Storage.openFileForWrite("LATER", temp, file)) return false;
  const bool complete = file.write(data, sizeof(data)) == sizeof(data);
  if (file.close() && complete && Storage.replaceFile(temp.c_str(), dest.c_str())) return true;
  Storage.remove(temp.c_str());
  return false;
}
}  // namespace later
