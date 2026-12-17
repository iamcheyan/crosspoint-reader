#pragma once

#include <I18n.h>

namespace later {

enum class UiText : uint8_t {
  Header,
  FilterAll,
  FilterFavorites,
  FilterLatest,
  Filter,
  Category,
  CategoryAll,
  Sync,
  SyncProgress,
  SyncFailed,
  NotSynced,
  Ruby,
  Favorite,
  Unfavorite,
  Body,
  Translation,
  Vocabulary,
  Grammar,
  Summary,
  ShowingRuby,
  HiddenRuby,
  Favorited,
  Unfavorited,
  SaveFailed,
  ArticleDetails,
  RubyFailed,
  LoadFailed,
  EpubFailed,
  SyncSuccess,
  NoArticlesMatched,
  IndexDownload,
  IndexValidation,
  ArticleDownload,
  CatalogValidation,
  Publication,
  SyncReset,
  SyncResetUnsaved,
  TranslationUnavailable,
  TranslationLanguage,
  SyncArticleCount,
  SyncFailureKept,
  Count,
};

inline const char* uiText(const UiText key) {
  static constexpr const char* kEnglish[] = {"Later Reading",
                                             "All articles",
                                             "Favorites",
                                             "Latest",
                                             "Scope",
                                             "Category",
                                             "All categories",
                                             "Sync articles",
                                             "Syncing…",
                                             "Sync failed; saved articles kept",
                                             "Not synced",
                                             "Furigana in body",
                                             "Add to favorites",
                                             "Remove from favorites",
                                             "Read body",
                                             "Translation",
                                             "Vocabulary",
                                             "Grammar",
                                             "Summary",
                                             "Shown",
                                             "Hidden",
                                             "Favorite added",
                                             "Favorite removed",
                                             "Could not save favorite",
                                             "Article",
                                             "Could not switch furigana",
                                             "Could not load articles or settings",
                                             "Could not create EPUB",
                                             "Sync complete",
                                             "No articles match the current filters",
                                             "Connecting / downloading index…",
                                             "Checking index…",
                                             "Downloading article",
                                             "Checking articles…",
                                             "Publishing articles…",
                                             "Sync complete; all scopes and categories",
                                             "All articles shown; filter reset not saved",
                                             "No translation available for the selected language",
                                             "Translation language",
                                             "articles",
                                             "Saved articles were kept"};
  static constexpr const char* kJapanese[] = {"あとで読む",
                                              "すべて",
                                              "お気に入り",
                                              "最新",
                                              "範囲",
                                              "カテゴリ",
                                              "すべてのカテゴリ",
                                              "記事を同期",
                                              "同期中…",
                                              "同期失敗（保存済みの記事は保持）",
                                              "未同期",
                                              "本文にふりがなを表示",
                                              "お気に入りに追加",
                                              "お気に入りから削除",
                                              "本文を読む",
                                              "翻訳",
                                              "語彙",
                                              "文法",
                                              "要約",
                                              "表示",
                                              "非表示",
                                              "お気に入りに追加しました",
                                              "お気に入りから削除しました",
                                              "お気に入りを保存できません",
                                              "記事",
                                              "ふりがなを切り替えられません",
                                              "記事または設定を読み込めません",
                                              "EPUBを作成できません",
                                              "同期しました",
                                              "現在の絞り込みに一致する記事がありません",
                                              "接続中・索引を取得中…",
                                              "索引を確認中…",
                                              "記事を取得中",
                                              "記事を確認中…",
                                              "記事を保存中…",
                                              "同期完了・すべての記事とカテゴリ",
                                              "全記事を表示（絞り込みの保存失敗）",
                                              "選択した言語の翻訳がありません",
                                              "翻訳言語",
                                              "記事",
                                              "保存済みの記事は保持されました"};
  static constexpr const char* kChinese[] = {"稍后阅读",
                                             "全部",
                                             "收藏",
                                             "最新",
                                             "范围",
                                             "分类",
                                             "全部分类",
                                             "同步文章",
                                             "正在同步…",
                                             "同步失败，已保留旧文章",
                                             "尚未同步",
                                             "正文显示假名",
                                             "加入收藏",
                                             "取消收藏",
                                             "阅读正文",
                                             "翻译",
                                             "词汇",
                                             "语法",
                                             "摘要",
                                             "显示",
                                             "隐藏",
                                             "已加入收藏",
                                             "已取消收藏",
                                             "收藏保存失败",
                                             "文章",
                                             "假名切换失败",
                                             "无法读取文章或设置",
                                             "无法创建 EPUB",
                                             "同步完成",
                                             "当前筛选条件下没有文章",
                                             "正在连接并下载索引…",
                                             "正在校验索引…",
                                             "正在下载文章",
                                             "正在校验文章…",
                                             "正在保存文章…",
                                             "同步完成，已显示全部范围和分类",
                                             "已显示全部文章，但筛选重置未保存",
                                             "所选语言没有可用的翻译",
                                             "翻译目标语言",
                                             "篇文章",
                                             "已保留原有文章"};
  static_assert(std::size(kEnglish) == static_cast<size_t>(UiText::Count) &&
                std::size(kJapanese) == static_cast<size_t>(UiText::Count) &&
                std::size(kChinese) == static_cast<size_t>(UiText::Count));
  const auto index = static_cast<size_t>(key);
  switch (I18N.getLanguage()) {
    case Language::JA:
      return kJapanese[index];
    case Language::ZH:
      return kChinese[index];
    default:
      return kEnglish[index];
  }
}

inline const char* categoryText(const std::string& category) {
  const bool zh = I18N.getLanguage() == Language::ZH;
  const bool ja = I18N.getLanguage() == Language::JA;
  if (category == "conversation") return zh ? "日常会话" : ja ? "日常会話" : "Conversation";
  if (category == "fairy-tale") return zh ? "童话" : ja ? "童話" : "Fairy tale";
  if (category == "story") return zh ? "故事" : ja ? "物語" : "Story";
  if (category == "science") return zh ? "科学" : ja ? "科学" : "Science";
  if (category == "essay") return zh ? "随笔" : ja ? "随筆" : "Essay";
  if (category == "fiction") return zh ? "小说" : ja ? "小説" : "Fiction";
  if (category == "diary") return zh ? "日记" : ja ? "日記" : "Diary";
  if (category == "news") return zh ? "新闻" : ja ? "ニュース" : "News";
  return category.empty() ? "—" : category.data();
}

}  // namespace later
