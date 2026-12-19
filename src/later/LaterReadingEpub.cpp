#include "LaterReadingEpub.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include "LaterReadingJson.h"
#include "LaterReadingLocale.h"
#include "LaterReadingProgress.h"

namespace later {
namespace {

void put16(std::string& out, const uint16_t value) {
  out.push_back(static_cast<char>(value & 0xff));
  out.push_back(static_cast<char>((value >> 8) & 0xff));
}

void put32(std::string& out, const uint32_t value) {
  put16(out, static_cast<uint16_t>(value & 0xffff));
  put16(out, static_cast<uint16_t>((value >> 16) & 0xffff));
}

uint32_t crc32(std::string_view data, uint32_t previous = 0) {
  uint32_t crc = ~previous;
  for (const unsigned char byte : data) {
    crc ^= byte;
    for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

struct ZipEntry {
  std::string name;
  uint32_t crc = 0;
  uint32_t size = 0;
  uint32_t offset = 0;
};

class StoredZip {
 public:
  StoredZip() = default;
  ~StoredZip() {
    if (file_.isOpen()) file_.close();
  }
  bool open(const std::string& path) {
    entries_.reserve(8);
    return Storage.openFileForWrite("LATER", path, file_);
  }
  void closeFile() {
    if (file_.isOpen()) file_.close();
  }
  // The chapter is the last entry. Patch its local header before writing the directory.
  void operator+=(char c) {
    if (error_) return;
    buffer_[used_++] = c;
    if (used_ == sizeof(buffer_)) flushChapter();
  }
  void operator+=(std::string_view text) {
    for (char c : text) *this += c;
  }
  bool add(const std::string& name, const std::string& content) {
    ZipEntry entry;
    entry.name = name;
    entry.crc = crc32(content);
    entry.size = static_cast<uint32_t>(content.size());
    std::string header;
    header.reserve(30 + name.size());
    put32(header, 0x04034b50u);
    put16(header, 20);
    put16(header, 0);
    put16(header, 0);
    put16(header, 0);
    put16(header, 0x21);
    put32(header, entry.crc);
    put32(header, entry.size);
    put32(header, entry.size);
    put16(header, static_cast<uint16_t>(name.size()));
    put16(header, 0);
    header += name;
    entry.offset = offset_;
    if (!write(header) || !write(content)) return false;
    entries_.push_back(std::move(entry));
    return true;
  }
  bool close() {
    flushChapter();
    const auto& chapter = entries_.back();
    std::string patch;
    put32(patch, chapter.crc);
    put32(patch, chapter.size);
    put32(patch, chapter.size);
    if (error_ || !file_.seek(chapter.offset + 14) || file_.write(patch.data(), patch.size()) != patch.size() ||
        !file_.seek(offset_))
      return false;
    const uint32_t directoryOffset = offset_;
    std::string directory;
    for (const auto& entry : entries_) {
      put32(directory, 0x02014b50u);
      put16(directory, 20);
      put16(directory, 20);
      put16(directory, 0);
      put16(directory, 0);
      put16(directory, 0);
      put16(directory, 0x21);
      put32(directory, entry.crc);
      put32(directory, entry.size);
      put32(directory, entry.size);
      put16(directory, static_cast<uint16_t>(entry.name.size()));
      put16(directory, 0);
      put16(directory, 0);
      put16(directory, 0);
      put16(directory, 0);
      put32(directory, 0);
      put32(directory, entry.offset);
      directory += entry.name;
    }
    std::string end;
    put32(end, 0x06054b50u);
    put16(end, 0);
    put16(end, 0);
    put16(end, static_cast<uint16_t>(entries_.size()));
    put16(end, static_cast<uint16_t>(entries_.size()));
    put32(end, static_cast<uint32_t>(directory.size()));
    put32(end, directoryOffset);
    put16(end, 0);
    if (!write(directory) || !write(end)) return false;
    const bool ok = file_.close();
    if (!ok) error_ = true;
    return ok;
  }

 private:
  char buffer_[256];
  size_t used_ = 0;
  void flushChapter() {
    if (!used_ || error_) return;
    auto& entry = entries_.back();
    const std::string_view bytes(buffer_, used_);
    entry.crc = crc32(bytes, entry.crc);
    entry.size += used_;
    if (entry.size > 512 * 1024 || !write(bytes)) error_ = true;
    used_ = 0;
  }
  bool write(std::string_view bytes) {
    if (bytes.empty()) return true;
    if (file_.write(bytes.data(), bytes.size()) != bytes.size()) {
      error_ = true;
      return false;
    }
    offset_ += static_cast<uint32_t>(bytes.size());
    return !error_;
  }
  HalFile file_;
  std::vector<ZipEntry> entries_;
  uint32_t offset_ = 0;
  bool error_ = false;
};

std::string_view selectLocalized(const JsonVariantConst map, const std::string& code) { return localized(map, code); }

std::string_view selectTranslation(const JsonVariantConst map, const std::string& code) { return map[code] | ""; }

void appendSegments(StoredZip& html, const JsonVariantConst segments, const bool showRuby) {
  if (!segments.is<JsonArrayConst>()) return;
  for (JsonVariantConst segment : segments.as<JsonArrayConst>()) {
    const char* text = segment["text"] | "";
    const char* reading = segment["reading"] | "";
    appendRenderedText(html, text, reading, showRuby);
  }
}

void appendPlainParagraphs(StoredZip& html, std::string_view text) {
  size_t start = 0;
  while (start <= text.size()) {
    const size_t newline = text.find('\n', start);
    const size_t end = newline == std::string::npos ? text.size() : newline;
    const std::string_view line(text.data() + start, end - start);
    if (!line.empty()) {
      html += "<p>";
      appendHtmlEscaped(html, line);
      html += "</p>";
    }
    if (newline == std::string::npos) break;
    start = newline + 1;
  }
}

void appendTitleSegments(StoredZip& html, const JsonVariantConst title, const bool showRuby) {
  if (title.is<const char*>()) {
    appendHtmlEscaped(html, title.as<const char*>() ? title.as<const char*>() : "");
    return;
  }
  if (title.is<JsonObjectConst>() && title["segments"].size() > 0) {
    appendSegments(html, title["segments"], showRuby);
    return;
  }
  appendHtmlEscaped(html, localized(title["translations"], "ja"));
}

void appendBody(StoredZip& html, const JsonObjectConst article, const bool showRuby) {
  html += "<h1>";
  appendTitleSegments(html, article["title"], showRuby);
  html += "</h1>";
  for (JsonVariantConst paragraph : article["paragraphs"].as<JsonArrayConst>()) {
    html += "<p>";
    for (JsonVariantConst sentence : paragraph["sentences"].as<JsonArrayConst>()) {
      appendSegments(html, sentence["segments"], showRuby);
    }
    html += "</p>";
  }
}

void appendTranslations(StoredZip& html, const JsonObjectConst article, const std::string& languageCode) {
  auto title = selectTranslation(article["title"]["translations"], languageCode);
  if (title.empty()) title = selectTranslation(article["title"], languageCode);
  html += "<h1>";
  if (title.empty())
    appendTitleSegments(html, article["title"], false);
  else
    appendHtmlEscaped(html, title);
  html += "</h1>";
  const auto translation = selectTranslation(article["translations"], languageCode);
  if (!translation.empty()) {
    appendPlainParagraphs(html, translation);
    return;
  }
  for (JsonVariantConst paragraph : article["paragraphs"].as<JsonArrayConst>()) {
    for (JsonVariantConst sentence : paragraph["sentences"].as<JsonArrayConst>()) {
      const auto text = selectTranslation(sentence["translations"], languageCode);
      if (!text.empty()) {
        appendPlainParagraphs(html, text);
      } else {
        html += languageCode == "zh-Hans" ? "<p>［此句缺少译文］</p>"
                : languageCode == "ja"    ? "<p>［この文の翻訳なし］</p>"
                                          : "<p>[Translation missing for this sentence]</p>";
      }
    }
  }
}

void appendVocabulary(StoredZip& html, const JsonObjectConst article, const std::string& languageCode) {
  html += "<h1>";
  appendHtmlEscaped(html, languageCode == "ja" ? "語彙" : "Vocabulary");
  html += "</h1>";
  for (JsonVariantConst item : article["vocabulary"].as<JsonArrayConst>()) {
    const char* expression = item["expression"] | "";
    const char* reading = item["reading"] | "";
    html += "<h2>";
    appendHtmlEscaped(html, expression);
    if (reading[0] != '\0' && std::strcmp(expression, reading) != 0) {
      html += "（";
      appendHtmlEscaped(html, reading);
      html += "）";
    }
    html += "</h2><p>";
    const JsonArrayConst parts = item["part_of_speech"].as<JsonArrayConst>();
    bool first = true;
    for (JsonVariantConst part : parts) {
      const char* value = part.as<const char*>();
      if (!value || value[0] == '\0') continue;
      if (!first) html += "、";
      appendHtmlEscaped(html, value);
      first = false;
    }
    const auto meaning = selectLocalized(item["meanings"], languageCode);
    if (!meaning.empty()) {
      if (!first) html += "：";
      appendHtmlEscaped(html, meaning);
    }
    html += "</p>";
  }
}

void appendGrammar(StoredZip& html, const JsonObjectConst article, const bool showRuby,
                   const std::string& languageCode) {
  html += "<h1>";
  appendHtmlEscaped(html, languageCode == "ja" ? "文法" : "Grammar");
  html += "</h1>";
  for (JsonVariantConst item : article["grammar"].as<JsonArrayConst>()) {
    const char* pattern = item["pattern"] | "";
    html += "<h2>";
    appendHtmlEscaped(html, pattern);
    html += "</h2>";
    const auto explanation = selectLocalized(item["explanation"], languageCode);
    const auto formation = selectLocalized(item["formation"], languageCode);
    if (!explanation.empty()) {
      html += "<p>";
      appendHtmlEscaped(html, explanation);
      html += "</p>";
    }
    if (!formation.empty()) {
      html += "<p>";
      appendHtmlEscaped(html, formation);
      html += "</p>";
    }
    for (JsonVariantConst example : item["examples"].as<JsonArrayConst>()) {
      html += "<p>";
      appendSegments(html, example["segments"], showRuby);
      html += "</p><p>";
      const auto translated = selectLocalized(example["translations"], languageCode);
      appendHtmlEscaped(html, translated);
      html += "</p>";
    }
  }
}

void beginXhtml(StoredZip& html, const std::string& title) {
  html +=
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE html>\n"
      "<html xmlns=\"http://www.w3.org/1999/xhtml\"><head><title>";
  appendHtmlEscaped(html, title);
  html += "</title><link rel=\"stylesheet\" type=\"text/css\" href=\"style.css\"/></head><body>";
}

std::string containerXml() {
  return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
         "<container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">"
         "<rootfiles><rootfile full-path=\"OEBPS/content.opf\" media-type=\"application/oebps-package+xml\"/>"
         "</rootfiles></container>";
}

std::string contentOpf(const std::string& id, const std::string& title, const std::string& language) {
  std::string xml =
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"2.0\" unique-identifier=\"bookid\">"
      "<metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:identifier id=\"bookid\">later-";
  appendHtmlEscaped(xml, id);
  xml += "</dc:identifier><dc:title>";
  appendHtmlEscaped(xml, title);
  xml += "</dc:title><dc:language>";
  appendHtmlEscaped(xml, language.empty() ? "ja" : language);
  xml +=
      "</dc:language></metadata><manifest>"
      "<item id=\"ncx\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/>"
      "<item id=\"css\" href=\"style.css\" media-type=\"text/css\"/>"
      "<item id=\"chapter\" href=\"text.xhtml\" media-type=\"application/xhtml+xml\"/>"
      "</manifest><spine toc=\"ncx\"><itemref idref=\"chapter\"/></spine></package>";
  return xml;
}

std::string tocNcx(const std::string& title) {
  std::string xml =
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      "<ncx xmlns=\"http://www.daisy.org/z3986/2005/ncx/\" version=\"2005-1\">"
      "<head><meta name=\"dtb:uid\" content=\"later-reading\"/></head><docTitle><text>";
  appendHtmlEscaped(xml, title);
  xml += "</text></docTitle><navMap><navPoint id=\"navPoint-1\" playOrder=\"1\"><navLabel><text>";
  appendHtmlEscaped(xml, title);
  xml += "</text></navLabel><content src=\"text.xhtml\"/></navPoint></navMap></ncx>";
  return xml;
}

std::string viewTitle(const JsonObjectConst article, const ArticleView view, const std::string& languageCode) {
  if (view == ArticleView::Vocabulary) return languageCode == "ja" ? "語彙" : "Vocabulary";
  if (view == ArticleView::Grammar) return languageCode == "ja" ? "文法" : "Grammar";
  if (view == ArticleView::Translation) {
    const auto translated = selectTranslation(article["title"]["translations"], languageCode);
    if (!translated.empty() && translated.size() <= 512) return std::string(translated);
  }
  return articleTitle(article["title"], "ja");
}

const char* suffixFor(const ArticleView view) {
  switch (view) {
    case ArticleView::Body:
      return "body";
    case ArticleView::Translation:
      return "translation";
    case ArticleView::Vocabulary:
      return "vocabulary";
    case ArticleView::Grammar:
      return "grammar";
  }
  return "body";
}

}  // namespace

// Recent books and automatic resume can bypass the article picker.
bool upgradeArticleCache(std::string& path) {
  const auto books = path.rfind("/books/");
  if (books == path.npos) return true;
  const auto id = parseArticlePath(path).id;
  if (id.empty()) return true;
  auto target = path;
  target.replace(books, 7, "/books-v2/");
  if (!Storage.exists(target.c_str())) {
    const auto json = path.substr(0, books + 1).append(id).append(".json");
    const auto suffix = std::string_view(path).substr(books + 7 + id.size());
    ArticleView view = ArticleView::Body;
    if (suffix.starts_with("-grammar")) view = ArticleView::Grammar;
    if (suffix.starts_with("-vocabulary")) view = ArticleView::Vocabulary;
    if (suffix.starts_with("-translation")) view = ArticleView::Translation;
    const char* code = suffix.ends_with("-zh-Hans.epub") ? "zh-Hans" : suffix.ends_with("-en.epub") ? "en" : "ja";
    std::string error;
    if (!buildArticleEpub(json, target, view, suffix == "-body-ruby.epub", code, error)) return false;
  }
  path = std::move(target);
  return true;
}

void loadArticlePreview(const std::string& epubPath, std::string& title, std::string& excerpt) {
  const auto id = parseArticlePath(epubPath).id;
  if (id.empty()) return;
  const auto json = epubPath.substr(0, epubPath.rfind("/articles/") + 10).append(id).append(".json");
  ArticleAllocator allocator;
  JsonDocument doc(&allocator);
  JsonDocument filter;
  filter["id"] = true;
  filter["title"] = true;
  filter["paragraphs"][0]["sentences"][0]["segments"][0]["text"] = true;
  if (!readArticleJson(json, doc, filter) || id != (doc["id"] | "")) return;
  auto preview = articleTitle(doc["title"], articleLocale());
  if (!preview.empty())
    title = std::move(preview);
  else if (I18N.getLanguage() == Language::JA)
    title = id;
  excerpt.clear();

  constexpr size_t maxBytes = 512;
  excerpt.reserve(maxBytes + 3);
  for (JsonVariantConst paragraph : doc["paragraphs"].as<JsonArrayConst>()) {
    for (JsonVariantConst sentence : paragraph["sentences"].as<JsonArrayConst>()) {
      for (JsonVariantConst segment : sentence["segments"].as<JsonArrayConst>()) {
        std::string_view text = segment["text"] | "";
        size_t n = std::min(text.size(), maxBytes - excerpt.size());
        while (n && n < text.size() && (text[n] & 0xc0) == 0x80) --n;
        excerpt.append(text.substr(0, n));
        if (n < text.size() || excerpt.size() == maxBytes) break;
      }
      if (excerpt.size() >= maxBytes - 3) break;
    }
    if (!excerpt.empty()) break;
  }
  if (!excerpt.empty() && !excerpt.ends_with("…")) excerpt += "…";
}

std::string articleEpubPath(const std::string& jsonPath, const ArticleSummary& article, const ArticleView view,
                            const bool showRuby, const std::string_view languageCode) {
  const size_t slash = jsonPath.find_last_of('/');
  const std::string directory = slash == std::string::npos ? std::string(".") : jsonPath.substr(0, slash);
  std::string name = directory + "/books-v2/" + article.id + "-" + suffixFor(view);
  if (view == ArticleView::Body && showRuby) name += "-ruby";
  if (view != ArticleView::Body) {
    name += languageCode == "zh-Hans" ? "-zh-Hans" : languageCode == "ja" ? "-ja" : "-en";
  }
  name += ".epub";
  return name;
}

bool buildArticleEpub(const std::string& jsonPath, const std::string& destPath, const ArticleView view,
                      const bool showRuby, const std::string& languageCode, std::string& error) {
  std::string id;
  std::string title;
  std::string language;
  ArticleAllocator allocator;
  JsonDocument doc(&allocator);
  {
    JsonDocument filter;
    for (const char* key : {"id", "title", "language"}) filter[key] = true;
    if (view == ArticleView::Body) {
      filter["paragraphs"][0]["sentences"][0]["segments"] = true;
    } else if (view == ArticleView::Translation) {
      filter["translations"] = true;
      filter["paragraphs"][0]["sentences"][0]["translations"] = true;
    } else {
      filter[view == ArticleView::Grammar ? "grammar" : "vocabulary"] = true;
    }
    if (!readArticleJson(jsonPath, doc, filter)) {
      error = "本地文章 JSON 损坏或超出内存限制";
      return false;
    }
    const JsonObjectConst article = doc.as<JsonObjectConst>();
    if (view == ArticleView::Translation) {
      bool available = !selectTranslation(article["translations"], languageCode).empty();
      for (JsonVariantConst paragraph : article["paragraphs"].as<JsonArrayConst>()) {
        for (JsonVariantConst sentence : paragraph["sentences"].as<JsonArrayConst>()) {
          if (!selectTranslation(sentence["translations"], languageCode).empty()) available = true;
        }
      }
      if (!available) {
        error = "translation-unavailable";
        return false;
      }
    }
    const char* idValue = article["id"] | "";
    if (!isSafeId(idValue)) {
      error = "文章 id 无效";
      return false;
    }
    id = idValue;
    title = viewTitle(article, view, languageCode);
    const char* languageValue = article["language"] | "ja";
    if (strlen(languageValue) > 32) {
      error = "文章语言无效";
      return false;
    }
    language = languageValue;
  }

  const size_t slash = destPath.find_last_of('/');
  if (slash == std::string::npos) {
    error = "EPUB 输出路径无效";
    return false;
  }
  const std::string directory = destPath.substr(0, slash);
  if (!Storage.ensureDirectoryExists(directory.c_str())) {
    error = "无法创建 EPUB 输出目录";
    return false;
  }
  const std::string temp = destPath + ".tmp";
  Storage.remove(temp.c_str());
  StoredZip zip;
  if (!zip.open(temp) || !zip.add("mimetype", "application/epub+zip") ||
      !zip.add("META-INF/container.xml", containerXml()) ||
      !zip.add("OEBPS/style.css",
               "body { margin: 0; padding: 0; }\nh1 { font-weight: bold; }\nh2 { font-weight: bold; }\np { margin: "
               "0.6em 0; }\n") ||
      !zip.add("OEBPS/content.opf", contentOpf(id, title, language)) || !zip.add("OEBPS/toc.ncx", tocNcx(title)) ||
      !zip.add("OEBPS/text.xhtml", "")) {
    zip.closeFile();
    Storage.remove(temp.c_str());
    error = "EPUB 写入失败";
    return false;
  }
  const auto article = doc.as<JsonObjectConst>();
  beginXhtml(zip, title);
  switch (view) {
    case ArticleView::Body:
      appendBody(zip, article, showRuby);
      break;
    case ArticleView::Translation:
      appendTranslations(zip, article, languageCode);
      break;
    case ArticleView::Vocabulary:
      appendVocabulary(zip, article, languageCode);
      break;
    case ArticleView::Grammar:
      appendGrammar(zip, article, showRuby, languageCode);
      break;
  }
  zip += "</body></html>";
  doc.clear();
  if (!zip.close()) {
    zip.closeFile();
    Storage.remove(temp.c_str());
    error = "EPUB 写入失败";
    return false;
  }
  if (!Storage.replaceFile(temp.c_str(), destPath.c_str())) {
    Storage.remove(temp.c_str());
    error = "EPUB 无法保存";
    return false;
  }
  return true;
}

}  // namespace later
