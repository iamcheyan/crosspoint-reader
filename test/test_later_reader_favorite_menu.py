from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


class LaterReaderFavoriteMenu(unittest.TestCase):
    def test_favorite_action_is_available_for_later_article_views(self):
        menu = (ROOT / "src/activities/reader/EpubReaderMenuActivity.cpp").read_text()
        self.assertIn("TOGGLE_LATER_FAVORITE", menu)
        builder = menu.split("void EpubReaderMenuActivity::buildMenuItems", 1)[1]
        self.assertIn("isLaterBody || isLaterTranslation", builder)
        self.assertIn("later::UiText::Favorite", menu)
        self.assertIn("later::UiText::Unfavorite", menu)

    def test_menu_action_toggles_persisted_favorite_state(self):
        menu = (ROOT / "src/activities/reader/EpubReaderMenuActivity.cpp").read_text()
        self.assertIn("LATER_READING.toggleFavorite", menu)
        self.assertIn("LATER_READING.isFavorite", menu)
        self.assertIn("toggleChecked", menu)

    def test_favorite_mutation_is_render_synchronized(self):
        menu = (ROOT / "src/activities/reader/EpubReaderMenuActivity.cpp").read_text()
        reader = (ROOT / "src/activities/reader/EpubReaderActivity.cpp").read_text()
        self.assertIn("RenderLock lock;", menu.split("if (selectedAction == MenuAction::TOGGLE_LATER_FAVORITE)", 1)[1].split("if (selectedAction == MenuAction::LATER_TRANSLATION_LANGUAGE)", 1)[0])
        self.assertIn("RenderLock lock;", reader.split("case MA::TOGGLE_LATER_FAVORITE:", 1)[1].split("case MA::LATER_TRANSLATION_LANGUAGE:", 1)[0])
        self.assertIn("RenderLock lock;", reader.split("void EpubReaderActivity::buildMoreActions()", 1)[1].split("std::string EpubReaderActivity::moreRowName", 1)[0])
        more_action = reader.split("void EpubReaderActivity::activateMoreRow", 1)[1]
        language_action = more_action.split("case MA::LATER_TRANSLATION_LANGUAGE:", 1)[1].split("case MA::ROTATE_SCREEN:", 1)[0]
        self.assertIn("RenderLock lock;", language_action)

    def test_article_controls_refresh_after_reader_returns(self):
        article = (ROOT / "src/activities/later/LaterArticleActivity.cpp").read_text()
        callback = article.split("std::move(reader)", 1)[1].split("void LaterArticleActivity::toggleFavorite", 1)[0]
        self.assertIn("rebuildRows()", callback)
        self.assertIn("RenderLock lock", callback)

    def test_reader_menu_contains_all_later_article_views(self):
        menu_header = (ROOT / "src/activities/reader/EpubReaderMenuActivity.h").read_text()
        menu = (ROOT / "src/activities/reader/EpubReaderMenuActivity.cpp").read_text()
        reader = (ROOT / "src/activities/reader/EpubReaderActivity.cpp").read_text()
        for action in ("TOGGLE_LATER_TRANSLATION", "OPEN_LATER_TRANSLATION", "OPEN_LATER_VOCABULARY", "OPEN_LATER_GRAMMAR"):
            self.assertIn(action, menu_header)
            self.assertIn(action, menu)
            self.assertIn(action, reader)

    def test_reader_back_skips_article_action_screen(self):
        article = (ROOT / "src/activities/later/LaterArticleActivity.cpp").read_text()
        callback = article.split("std::move(reader)", 1)[1].split("void LaterArticleActivity::toggleFavorite", 1)[0]
        self.assertIn("finish();", callback)
        self.assertIn("return;", callback)

    def test_reader_open_failures_reach_list_without_old_controls(self):
        reader = (ROOT / "src/activities/reader/ReaderActivity.cpp").read_text()
        article = (ROOT / "src/activities/later/LaterArticleActivity.cpp").read_text()
        listing = (ROOT / "src/activities/later/LaterReadingActivity.cpp").read_text()
        self.assertIn("setResult(ReaderOpenFailure{})", reader)
        self.assertIn("returnFromStandaloneArticle(id, true)", reader)
        self.assertIn("wasScreenTouchReleased()", listing.split("bool LaterReadingActivity::handleCustomInput()", 1)[1])
        self.assertIn("renderer.clearScreen()", listing.split("void LaterReadingActivity::render(", 1)[1])
        self.assertGreaterEqual(article.count("setResult(ReaderOpenFailure{})"), 3)
        self.assertIn("std::holds_alternative<ReaderOpenFailure>(result.data)", listing)
        self.assertIn("syncResultVisible_ = true", listing.split("std::holds_alternative<ReaderOpenFailure>(result.data)", 1)[1].split("void LaterReadingActivity::render", 1)[0])

    def test_sync_grid_exposes_only_visible_action(self):
        listing = (ROOT / "src/activities/later/LaterReadingActivity.cpp").read_text()
        count = listing.split("int LaterReadingActivity::listCount() const", 1)[1].split("const char*", 1)[0]
        action = listing.split("void LaterReadingActivity::activateIndex", 1)[1].split("void LaterReadingActivity::openArticle", 1)[0]
        self.assertIn("tab_ == 3", count)
        self.assertIn("return 1", count)
        self.assertIn("index == 0", action)
        self.assertIn("return;", action.split("if (tab_ == 3)", 1)[1])
        self.assertIn("closeRouting()", listing.split("void LaterReadingActivity::render", 1)[1])

    def test_language_change_reopens_language_dependent_views_after_popup(self):
        reader = (ROOT / "src/activities/reader/EpubReaderActivity.cpp").read_text()
        reload = reader.split("void EpubReaderActivity::reloadLaterLanguageView(", 1)[1].split("void EpubReaderActivity::onReaderMenuConfirm", 1)[0]
        for action in ("OPEN_LATER_TRANSLATION", "OPEN_LATER_VOCABULARY", "OPEN_LATER_GRAMMAR"):
            self.assertIn(action, reload)
        callback = reader.split("const auto& menu = std::get<MenuResult>(result.data)", 1)[1].split("// Runs on the render task", 1)[0]
        self.assertIn("menu.laterLanguageSelected", callback)
        self.assertIn("reloadLaterLanguageView(menu.previousLaterEnglish)", callback)
        overlay = reader.split("void EpubReaderActivity::handleOverlayInput()", 1)[1].split("const auto fastRedraw", 1)[0]
        self.assertLess(overlay.index("overlayPopup.handleInput"), overlay.index("reloadLaterLanguageView(previousLaterEnglish)"))
        self.assertIn("pendingLaterLanguageReload", overlay)
        failure = reader.split("auto showViewFailure =", 1)[1].split("bool loaded;", 1)[0]
        self.assertIn("previousEnglish", failure)
        self.assertIn("setTranslationEnglish(previousEnglish == 1)", failure)
        self.assertIn("UiText::SaveFailed", failure)

    def test_more_panel_action_also_toggles_favorite(self):
        reader = (ROOT / "src/activities/reader/EpubReaderActivity.cpp").read_text()
        self.assertIn("MA::TOGGLE_LATER_FAVORITE", reader)
        self.assertIn("LATER_READING.toggleFavorite", reader)


if __name__ == "__main__":
    unittest.main()
