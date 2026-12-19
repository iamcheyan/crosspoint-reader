#include <HalStorage.h>

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "later/LaterReadingEpub.h"
#include "later/LaterReadingProgress.h"
#include "later/LaterReadingText.h"

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  const std::string root = argv[1];
  const std::string jsonPath = argv[2];
  later::ArticleSummary summary;
  summary.id = "sample";
  std::string error;
  const struct {
    later::ArticleView view;
    bool ruby;
    const char* name;
  } cases[] = {{later::ArticleView::Body, false, "body"},
               {later::ArticleView::Body, true, "body-ruby"},
               {later::ArticleView::Translation, false, "translation"},
               {later::ArticleView::Vocabulary, false, "vocabulary"},
               {later::ArticleView::Grammar, false, "grammar"}};
  for (const auto& item : cases) {
    const auto path = [&](const char* code) {
      return later::articleEpubPath(jsonPath, summary, item.view, item.ruby, code);
    };
    assert((path("ja") == path("en")) == (item.view == later::ArticleView::Body));
    assert((path("zh-Hans") == path("en")) == (item.view == later::ArticleView::Body));
    const std::string dest = root + "/" + item.name + ".epub";
    if (!later::buildArticleEpub(jsonPath, dest, item.view, item.ruby, "zh-Hans", error)) {
      std::cerr << item.name << ": " << error << "\n";
      return 1;
    }
  }
  const std::string missingJson = root + "/missing-translation.json";
  std::ofstream(missingJson)
      << R"({"id":"sample","title":"題","paragraphs":[{"sentences":[{"segments":[{"text":"本文"}]}]}]})";
  const auto missingDest = root + "/missing-translation.epub";
  assert(!later::buildArticleEpub(missingJson, missingDest, later::ArticleView::Translation, false, "zh-Hans", error));
  assert(!std::filesystem::exists(missingDest));
  // A stale translation cache must not turn missing content into a successful build.
  std::ofstream(missingDest) << "old cache";
  error.clear();
  assert(!later::buildArticleEpub(missingJson, missingDest, later::ArticleView::Translation, false, "zh-Hans", error));
  assert(error == "translation-unavailable");
  assert(std::filesystem::file_size(missingDest) == 9);
  std::filesystem::remove(missingDest);
  const std::string englishOnly = root + "/english-only.json";
  std::ofstream(englishOnly)
      << R"({"id":"sample","title":"題","translations":{"en":"English only"},"paragraphs":[{"sentences":[{"translations":{"en":"English sentence"}}]}]})";
  assert(!later::buildArticleEpub(englishOnly, missingDest, later::ArticleView::Translation, false, "zh-Hans", error));
  assert(error == "translation-unavailable");
  const std::string partialJson = root + "/partial.json";
  std::ofstream(partialJson)
      << R"({"id":"sample","title":"題","paragraphs":[{"sentences":[{"translations":{"zh-Hans":"前句"}},{"translations":{"en":"must not fall back"}},{"translations":{"zh-Hans":"后句"}}]}]})";
  assert(later::buildArticleEpub(partialJson, root + "/partial.epub", later::ArticleView::Translation, false, "zh-Hans",
                                 error));
  assert(later::buildArticleEpub(jsonPath, root + "/grammar-ja.epub", later::ArticleView::Grammar, false, "ja", error));
  setenv("LATER_TEST_ROOT", root.c_str(), 1);
  const std::string dir = "/later-reading/generations/g-1/articles/";
  std::filesystem::create_directories(laterTestPath(dir));
  std::filesystem::copy_file(jsonPath, laterTestPath(dir + "sample.json"));
  for (const auto& item : cases) {
    std::string title = "Grammar";
    std::string excerpt;
    const auto path = later::articleEpubPath(dir + "sample.json", summary, item.view, item.ruby, "zh-Hans");
    later::loadArticlePreview(path, title, excerpt);
    assert(title == "楽しい" && excerpt == "今日は…");
  }
  assert(std::string(later::categoryText("diary")) == "日記");
  for (auto language : {Language::ZH, Language::EN}) {
    I18N.value = language;
    std::string title, excerpt;
    later::loadArticlePreview(dir + "books/sample-body.epub", title, excerpt);
    assert(title == (language == Language::ZH ? "快乐的" : "Happy"));
  }
  I18N.value = Language::JA;
  std::string legacy = dir + "books/sample-body-ruby.epub";
  std::filesystem::create_directories(laterTestPath(dir + "books"));
  std::ofstream(laterTestPath(legacy)) << "old cache";
  uint8_t position[10] = {};
  const auto oldPath = legacy;
  assert(later::upgradeArticleCache(legacy));
  assert(legacy == dir + "books-v2/sample-body-ruby.epub" && Storage.exists(legacy.c_str()));
  const auto oldCache = laterTestPath("/.crosspoint/old");
  std::filesystem::create_directories(oldCache);
  const auto resolve = [&](const std::string& path) {
    assert(path == oldPath);
    return std::string("/.crosspoint/old");
  };
  const char bytes[10] = {0, 0, 3, 0, 9, 0, 17};
  for (int size : {4, 6, 10, 7, 11}) {
    const auto file = oldCache / "progress.bin";
    std::ofstream(file).write(bytes, std::min(size, 10));
    if (size == 11) std::ofstream(file, std::ios::app).put('x');
    assert(later::loadLegacyProgress(legacy, position, resolve) == (size == 7 || size == 11 ? 0 : size));
    if (size == 10) assert(position[2] == 3 && position[6] == 17);
    assert(std::filesystem::file_size(file) == static_cast<size_t>(size));
  }
  assert(Storage.exists(oldPath.c_str()));
  assert(!later::loadLegacyProgress(oldPath, position, resolve));
  position[6] = 42;
  assert(later::saveProgress(oldPath, position));
  position[6] = 0;
  assert(later::loadProgress(legacy, position) && position[6] == 42);
  const std::string translation = dir + "books-v2/sample-translation-zh-Hans.epub";
  assert(!later::loadProgress(translation, position));
  position[6] = 88;
  assert(later::saveProgress(translation, position));
  assert(later::loadProgress(legacy, position) && position[6] == 42);
  assert(std::string(later::uiText(later::UiText::EpubFailed)) == "EPUBを作成できません");
  std::string title = "Other";
  std::string excerpt;
  later::loadArticlePreview("/books/sample-body.epub", title, excerpt);
  later::loadArticlePreview(dir + "books/missing-body.epub", title, excerpt);
  assert(title == "Other" && excerpt.empty());
  std::string longText;
  for (int i = 0; i < 200; ++i) longText += "春";
  std::ofstream(laterTestPath(dir + "sample.json"))
      << R"({"id":"sample","title":"春","paragraphs":[{"sentences":[{"segments":[{"text":")" << longText
      << R"("}]}]}]})";
  later::loadArticlePreview(dir + "books/sample-body-ruby.epub", title, excerpt);
  assert(title == "春" && excerpt == longText.substr(0, 510) + "…");
  return 0;
}
