#include "LaterReadingCore.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {

later::ArticleSummary article(const std::string& id, const std::string& date, const std::string& category) {
  later::ArticleSummary summary;
  summary.id = id;
  summary.path = "articles/" + id + ".json";
  summary.title = id;
  summary.date = date;
  summary.category = category;
  return summary;
}

}  // namespace

TEST(LaterReadingConfig, DefaultsUseCanonicalPublicRepository) {
  later::RepoConfig config;
  std::string error;
  ASSERT_TRUE(later::parseRepoConfig("", config, error));
  EXPECT_EQ(config.owner, "iamcheyan");
  EXPECT_EQ(config.repository, "japanese-daily-reading");
  EXPECT_EQ(config.ref, "main");
  EXPECT_EQ(config.rawBaseUrl(), "https://raw.githubusercontent.com/iamcheyan/japanese-daily-reading/main/");
  EXPECT_EQ(config.articleUrl("articles/coffee.json"), config.rawBaseUrl() + "articles/coffee.json");
}

TEST(LaterReadingConfig, ParsesDotenvAndIgnoresWifiKeys) {
  later::RepoConfig config;
  std::string error;
  const std::string env = "# SD config\nWIFI_SSID=home\nLATER_READING_REPO=\"https://github.com/example/daily/\"\n"
                          "LATER_READING_REF=release/v2\n";
  ASSERT_TRUE(later::parseRepoConfig(env, config, error)) << error;
  EXPECT_EQ(config.owner, "example");
  EXPECT_EQ(config.repository, "daily");
  EXPECT_EQ(config.ref, "release/v2");
}

TEST(LaterReadingConfig, RejectsUnsafeRepositoryAndRefInputs) {
  for (const std::string env : {"LATER_READING_REPO=http://github.com/a/b", "LATER_READING_REPO=https://user@example.org/a/b",
                                "LATER_READING_REPO=https://github.com/a", "LATER_READING_REPO=https://github.com/a/../b",
                                "LATER_READING_REPO=https://github.com/a/b?token=x", "LATER_READING_REPO=https://example.com/a/b",
                                "LATER_READING_REPO=https://github.com/a/b\nLATER_READING_REF=../main",
                                "LATER_READING_REF=main%2f.."}) {
    later::RepoConfig config;
    std::string error;
    EXPECT_FALSE(later::parseRepoConfig(env, config, error)) << env;
    EXPECT_FALSE(error.empty());
  }
}

TEST(LaterReadingPaths, RejectsTraversalAndUnsafeIds) {
  for (const std::string path : {"../articles/x.json", "articles/../x.json", "articles/x/../../y.json", "articles/.json",
                                 "articles/.hidden.json", "articles/a%2fb.json", "articles/a/b.json", "other/x.json",
                                 "articles/x.txt", "articles/x.json/"}) {
    std::string id;
    EXPECT_FALSE(later::isValidArticlePath(path, id)) << path;
  }
  std::string id;
  ASSERT_TRUE(later::isValidArticlePath("articles/coffee-after_work.json", id));
  EXPECT_EQ(id, "coffee-after_work");
}

TEST(LaterReadingPaths, ValidatesDatesAndCategories) {
  std::string date;
  EXPECT_TRUE(later::normalizeDate("2026-12-16", date));
  EXPECT_EQ(date, "2026-12-16");
  EXPECT_FALSE(later::normalizeDate("2026-13-01", date));
  EXPECT_FALSE(later::normalizeDate("2026-1-1", date));
  EXPECT_FALSE(later::normalizeDate("2026-12-16T", date));
  EXPECT_EQ(later::categoryLabel("conversation"), "conversation");
  EXPECT_EQ(later::categoryLabel(""), "unknown");
}

TEST(LaterReadingFilters, SortsNewestFirstAndSupportsFavoritesAndCategory) {
  const std::vector<later::ArticleSummary> articles = {article("a", "2026-12-01", "news"),
                                                       article("b", "2026-12-03", "news"),
                                                       article("c", "2026-12-02", "fairy-tale")};
  auto order = later::filterArticleIndexes(articles, {"a"}, later::Filter::All, "");
  ASSERT_EQ(order.size(), 3u);
  EXPECT_EQ(order[0], 1u);
  EXPECT_EQ(order[1], 2u);
  EXPECT_EQ(order[2], 0u);

  order = later::filterArticleIndexes(articles, {"a"}, later::Filter::Favorites, "");
  ASSERT_EQ(order.size(), 1u);
  EXPECT_EQ(order[0], 0u);

  order = later::filterArticleIndexes(articles, {"a"}, later::Filter::All, "news");
  ASSERT_EQ(order.size(), 2u);
  EXPECT_EQ(order[0], 1u);
  EXPECT_EQ(order[1], 0u);
}

TEST(LaterReadingFilters, LatestIsBoundedToTen) {
  std::vector<later::ArticleSummary> articles;
  for (int i = 0; i < 14; ++i) articles.push_back(article("a" + std::to_string(i), "2026-01-" + std::to_string(i + 10), "news"));
  const auto order = later::filterArticleIndexes(articles, {}, later::Filter::Latest, "");
  ASSERT_EQ(order.size(), later::kLatestCount);
  EXPECT_EQ(articles[order.front()].id, "a13");
  auto resumed = later::filterArticleIndexes(articles, {}, later::Filter::Latest, "", "a0");
  ASSERT_EQ(resumed.size(), later::kLatestCount + 1);
  EXPECT_EQ(resumed.back(), 0u);
  resumed = later::filterArticleIndexes(articles, {}, later::Filter::Favorites, "other", "a1");
  EXPECT_EQ(resumed, std::vector<size_t>{1});
  EXPECT_EQ(later::filterArticleIndexes(articles, {}, later::Filter::Latest, "", "a13"), order);
  EXPECT_EQ(later::filterArticleIndexes(articles, {}, later::Filter::Latest, "", "missing"), order);
}

TEST(LaterReadingRender, EscapesHtmlAndOmitsFuriganaUnlessEnabled) {
  std::string hidden;
  later::appendRenderedText(hidden, "仕事<&\"", "しごと", false);
  EXPECT_EQ(hidden, "仕事&lt;&amp;&quot;");

  std::string shown;
  later::appendRenderedText(shown, "仕事", "しごと", true);
  EXPECT_EQ(shown, "<ruby>仕事<rt>しごと</rt></ruby>");
}

TEST(LaterReadingRender, MapsUiLanguageToJsonTranslationKey) {
  EXPECT_EQ(later::translationForLanguage("ZH"), "zh-Hans");
  EXPECT_EQ(later::translationForLanguage("JA"), "ja");
  EXPECT_EQ(later::translationForLanguage("EN"), "en");
}
