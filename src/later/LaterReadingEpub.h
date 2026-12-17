#pragma once

#include <string>

#include "LaterReadingCore.h"

namespace later {

enum class ArticleView : uint8_t { Body = 0, Translation = 1, Vocabulary = 2, Grammar = 3 };

bool upgradeArticleCache(std::string& epubPath);
void loadArticlePreview(const std::string& epubPath, std::string& title, std::string& excerpt);

// Builds a small reflowable EPUB from the stored article JSON. A completed
// temporary file atomically replaces destPath; failure leaves it unchanged.
bool buildArticleEpub(const std::string& jsonPath, const std::string& destPath, ArticleView view, bool showRuby,
                      const std::string& languageCode, std::string& error);
std::string articleEpubPath(const std::string& jsonPath, const ArticleSummary& article, ArticleView view,
                            bool showRuby, std::string_view languageCode);

}  // namespace later
