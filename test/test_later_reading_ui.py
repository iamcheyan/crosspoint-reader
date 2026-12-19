"""Later Reading UI contracts. Exercise actual button edges with the X3 simulator too."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / 'src/activities/later/LaterReadingActivity.cpp').read_text()


def method(name):
    start = SOURCE.index('LaterReadingActivity::' + name + '(')
    opening = SOURCE.index('{', start)
    depth = 0
    for index in range(opening, len(SOURCE)):
        depth += SOURCE[index] == '{'
        depth -= SOURCE[index] == '}'
        if depth == 0:
            return SOURCE[opening:index + 1]
    raise AssertionError(f'unclosed method: {name}')


class LaterReadingUi(unittest.TestCase):
    def test_local_entry_and_confirmed_sync_only(self):
        self.assertIn('LATER_READING.load(', method('onEnter'))
        self.assertIn('loadSucceeded = LATER_READING.load(error)', method('onEnter'))
        self.assertIn('WIFI_STORE.loadFromFile()', method('onEnter'))
        self.assertIn('&& loadSucceeded)', method('onEnter'))
        for name in ('onEnter', 'rebuildRows'):
            self.assertNotRegex(method(name), r'WiFi|startSync|runSync|\.sync\(')
        self.assertGreaterEqual(SOURCE.count('startSync('), 3)
        self.assertNotIn('startSync()', method('onTabAction'))
        self.assertIn('startSync();', method('handleButtons'))
        self.assertIn('if (tab_ == 3)', method('activateIndex'))
        self.assertIn('index == 4', method('activateIndex'))
        self.assertIn('WiFi.mode(WIFI_STA)', method('startSync'))
        self.assertIn('shutdownWifi()', method('runSync'))

    def test_wifi_selection_exit_closes_sync_log(self):
        start = method('startSync')
        exit_handler = method('onExit')
        self.assertIn('syncAwaitingWifi_ = true;', start)
        self.assertLess(start.index('syncAwaitingWifi_ = false;'), start.index('if (result.isCancelled)'))
        self.assertIn('if (syncAwaitingWifi_)', exit_handler)
        self.assertIn('result=cancelled phase=wifi', exit_handler)
        self.assertLess(exit_handler.index('syncAwaitingWifi_ = false;'), exit_handler.index('shutdownWifi();'))

    def test_x3_home_routes_to_later_reading(self):
        manager = (ROOT / 'src/activities/ActivityManager.cpp').read_text()
        home = manager.split('void ActivityManager::goHome(', 1)[1]
        x3_route, other_devices = home.split('if (initialMenuItem == HomeMenuItem::NONE', 1)
        self.assertIn('if (gpio.deviceIsX3())', x3_route)
        self.assertIn('goToLaterReading({}, cleanInitialRefresh)', x3_route)
        self.assertIn('initialMenuItem == HomeMenuItem::OPDS_BROWSER', x3_route)
        self.assertIn('goToBrowser();', x3_route)
        self.assertIn('std::make_unique<HomeActivity>', other_devices)

    def test_sync_page_shows_metadata_and_starts_without_confirmation(self):
        grid = (ROOT / 'src/activities/later/LaterReadingGrid.cpp').read_text()
        activity = (ROOT / 'src/activities/later/LaterReadingActivity.cpp').read_text()
        text = (ROOT / 'src/later/LaterReadingText.h').read_text()
        self.assertIn('later::UiText::Repository', grid)
        self.assertIn('later::UiText::Ref', grid)
        self.assertIn('WIFI_STORE.getLastConnectedSsid()', grid)
        self.assertIn('later::UiText::SavedArticles', grid)
        self.assertIn('later::UiText::CheckUpdates', grid)
        self.assertIn('if (tab_ == 3)', activity)
        self.assertIn('index == 4', activity)
        self.assertNotIn('showSyncConfirmation', activity)
        tab_action = activity.split('void LaterReadingActivity::onTabAction', 1)[1].split('void LaterReadingActivity::stepTab', 1)[0]
        self.assertNotIn('startSync()', tab_action)
        rows = method('rebuildRows')
        self.assertIn('if (tab_ == 3)', rows)
        self.assertIn('later::UiText::CheckUpdates', rows)
        for label in ('"Repository"', '"対象リポジトリ"', '"目标仓库"', '"Check for updates"', '"检查更新"'):
            self.assertIn(label, text)

    def test_only_articles_or_disabled_placeholder(self):
        rows = method('rebuildRows')
        self.assertIn('empty.enabled = false', rows)
        self.assertIn('STR_LATER_EMPTY', rows)
        self.assertIn('STR_LATER_NO_MATCH', rows)
        self.assertIn('UiText::CategoryAll', rows)
        self.assertIn('tab_ == 1 && !categoryOpen_', rows)
        self.assertIn('row.label = article.title.c_str()', rows)
        self.assertNotIn('FOOTER_COUNT', SOURCE)
        self.assertIn('openArticle(index, gpio.deviceIsX3())', method('activateIndex'))
        self.assertNotIn('openArticle(ringPos() - 1, false)', method('onEnter'))
        self.assertIn('listResume.recentId', method('prepareForSleep'))
        activate = method('openArticle')
        self.assertIn('>= visibleArticles_.size()', activate)
        self.assertIn('visibleArticles_[index]', activate)
        self.assertIn('makeUniqueNoThrow<LaterArticleActivity>', activate)

    def test_front_keys_and_list_navigation_are_separate(self):
        actions = method('handleButtons')
        self.assertIn('wasLongPressed(Button::Confirm, ACTION_HOLD_MS)', actions)
        self.assertIn('recentAscending_ = !recentAscending_', actions)
        self.assertIn('favoriteAscending_ = !favoriteAscending_', actions)
        self.assertIn('ringPos() == 0', actions)
        self.assertIn('activateIndex(ringPos() - 1)', actions)
        self.assertIn('buildTabBar(screen)', method('buildScreen'))
        self.assertIn('syncTabListViewport', method('buildScreen'))

    def test_resume_includes_filtered_article(self):
        self.assertIn('resumeArticleId_', method('rebuildRows'))
        self.assertIn('resumeArticleId_.clear()', method('runSync'))

    def test_home_is_not_reader_back(self):
        reader = ROOT / 'src/activities/reader'
        for source, action in [('ReaderActivity.cpp', 'EndOfBookOptions::Action::GoHome'),
                               ('EpubReaderActivity.cpp', 'MenuAction::GO_HOME')]:
            branch = (reader / source).read_text().split(action + ':', 1)[1].split('return', 1)[0]
            self.assertIn('onGoHome();', branch)
        self.assertIn('->leaveReader()', (reader / 'ReaderActivity.cpp').read_text())

    def test_detail_ruby_value_is_live(self):
        detail = (ROOT / 'src/activities/later/LaterArticleActivity.cpp').read_text()
        screen = detail.split('LaterArticleActivity::buildScreen(', 1)[1].split('\n}', 1)[0]
        self.assertIn('LATER_READING.rubyEnabled()', screen)

    def test_reader_switch_uses_prepared_path_without_regeneration(self):
        detail = (ROOT / 'src/activities/later/LaterArticleActivity.cpp').read_text()
        prepared = detail.split('LaterArticleActivity::openPreparedView(', 1)[1].split('\n}', 1)[0]
        self.assertIn('openPreparedView(next.path, next.recoveryPath, next.recoveryEnglish, false, false, next.recoveryRuby)', prepared)
        self.assertIn('Unable to allocate reader for article view', prepared)
        self.assertIn('message_ = later::uiText(later::UiText::EpubFailed)', prepared)
        self.assertIn('requestUpdate()', prepared)
        self.assertNotIn('buildArticleEpub', prepared)
        self.assertNotIn('openView(', prepared)
        direct = detail.split('LaterArticleActivity::openView(', 1)[1].split('\n}', 1)[0]
        self.assertIn('view == later::ArticleView::Translation', direct)
        self.assertIn('buildArticleEpub', direct)

    def test_boot_home_and_top_navigation(self):
        main = (ROOT / 'src/main.cpp').read_text()
        self.assertEqual(main.count('activityManager.goToLaterReading({}, cleanInitialHome);'), 2)
        self.assertIn('stepTab(-1)', method('handleCustomInput'))
        self.assertIn('stepTab(1)', method('handleCustomInput'))
        self.assertIn('if (!gpio.deviceIsX3())\n      finish();', method('handleButtons'))
        self.assertNotIn('popup_', SOURCE)
        self.assertIn('int tabCount() const override { return 5; }',
                      (ROOT / 'src/activities/later/LaterReadingActivity.h').read_text())
        self.assertIn('onGoHome();', method('onTabAction'))
        self.assertIn('stepTab(1)', method('handleButtons'))
        self.assertNotIn('onTabAction((tab_ + direction', method('stepTab'))
        self.assertIn('if (ringPos() == 0 && tab_ == 3)', method('handleButtons'))
        self.assertIn('onGoHome();', method('onTabAction'))
        self.assertIn('else if (!gpio.deviceIsX3())\n      finish();', method('handleButtons'))
        self.assertNotIn('if (gpio.deviceIsX3())\n        onGoHome();', method('handleButtons'))
        self.assertIn('for (const auto* label : {tr(STR_BROWSE_FILES), tr(STR_LIBRARY), tr(STR_SETTINGS_TITLE)})',
                      method('rebuildRows'))
        self.assertIn('Category', method('tabLabel'))
        self.assertNotIn('Cats', method('tabLabel'))
        self.assertIn('bitmapFromIcon(favoriteAscending_ ? icon_later_star_up_24 : icon_later_star_down_24)', SOURCE)
        self.assertIn('bitmapFromIcon(icon_refresh_cw_24)', SOURCE)
        self.assertIn('const char* LaterReadingActivity::headerTitle() const { return nullptr; }', SOURCE)
        self.assertIn('setCleanInitialRefresh(cleanInitialRefresh)', SOURCE)
        list_base = (ROOT / 'src/activities/UiListActivity.cpp').read_text()
        self.assertIn('consumeCleanInitialRefresh() ? HalDisplay::HALF_REFRESH', list_base)
        self.assertIn('fui::Insets{static_cast<int16_t>(metrics.topPadding), 0,', SOURCE)

    def test_side_button_long_press_actions_are_configurable(self):
        settings = (ROOT / 'src/SettingsList.cpp').read_text()
        config = (ROOT / 'src/CrossPointSettings.h').read_text()
        activity = method('handleCustomInput')
        self.assertIn('laterReadingLeftLongPressAction', settings)
        self.assertIn('laterReadingRightLongPressAction', settings)
        self.assertIn('STR_LATER_LEFT_LONG_PRESS', settings)
        self.assertIn('STR_LATER_RIGHT_LONG_PRESS', settings)
        self.assertIn('laterReadingLeftLongPressAction', config)
        self.assertIn('laterReadingRightLongPressAction', config)
        self.assertIn('wasLongPressed(Button::Up', activity)
        self.assertIn('wasLongPressed(Button::Down', activity)
        self.assertIn('wasPressed(Button::Up)', activity)
        self.assertIn('wasPressed(Button::Down)', activity)
        self.assertIn('wasReleased(Button::Up)', activity)
        self.assertIn('wasReleased(Button::Down)', activity)
        self.assertNotIn('wasLongPressed(Button::Left', activity)
        self.assertNotIn('wasLongPressed(Button::Right', activity)
        self.assertIn('X3_LR_LONG_PRESS_FAVORITES', config)
        self.assertIn('X3_LR_LONG_PRESS_SYNC', config)
        actions = method('runLongPressAction')
        self.assertIn('onTabAction(2)', actions)
        self.assertIn('case CrossPointSettings::X3_LR_LONG_PRESS_SYNC:', actions)
        self.assertIn('if (tab_ != 3)', actions)
        self.assertIn('onTabAction(3);', actions)
        self.assertIn('startSync();', actions)
        self.assertIn('onTabAction(4)', actions)
        self.assertIn('moveRingTo(1)', actions)

    def test_sync_stays_confirmed(self):
        store_source = (ROOT / 'src/later/LaterReadingStore.cpp').read_text()
        self.assertIn('#include <SecureHttpClient.h>', store_source)
        self.assertIn('WifiPowerSaveGuard psGuard;', store_source)
        self.assertIn('client->setFollowRedirects(0);', store_source)
        self.assertIn('client->setReuse(true);', store_source)
        self.assertNotIn('esp_http_client', store_source)
        self.assertIn('return "TLS 握手内存不足";', store_source)
        sync_log = (ROOT / 'src/later/LaterReadingSyncLog.h').read_text()
        self.assertIn('formatLogTimestamp', sync_log)
        self.assertIn('writeSyncLogPrefix(file)', sync_log)
        logger = (ROOT / 'lib/Logging/Logging.cpp').read_text()
        self.assertIn('formatLogTimestamp(timestamp, sizeof(timestamp))', logger)
        self.assertIn('"[%s] [%lu ms] [%s] [%s] "', logger)
        timestamp_header = (ROOT / 'src/util/LogTimestamp.h').read_text()
        self.assertIn('.%03ldZ', timestamp_header)
        crash_source = (ROOT / 'lib/hal/HalSystem.cpp').read_text()
        self.assertIn('formatLogTimestamp(timestamp, sizeof(timestamp))', crash_source)
        self.assertIn('info += stamp + "Reset reason:', crash_source)
        self.assertIn('info += stamp + "Stack memory:', crash_source)
        sync = method('runSync')
        for stage in ('IndexDownload', 'IndexValidation', 'ArticleDownload', 'CatalogValidation', 'Publication'):
            self.assertIn('SyncStage::' + stage, sync)
        self.assertGreaterEqual(sync.count('requestUpdateAndWait()'), 2)
        self.assertIn('resetFiltersForSync()', sync)
        self.assertIn('SyncResetUnsaved', sync)
        self.assertIn('SyncSuccess', sync)
        self.assertIn('visibleArticles_.size()', sync)
        self.assertIn('later::syncLogLine(uiLog)', sync)
        self.assertIn('later::syncLogLine(progressLine)', sync)
        self.assertIn('statusMessage_ = later::uiText(text)', sync)
        self.assertIn('syncDetail_ = error', sync)
        self.assertLess(sync.index('later::syncLogLine(uiLog)'), sync.index('later::syncLogLine("sync end")'))
        self.assertIn('settings=%s', sync)
        for vector in ('rows_', 'subtitles_', 'visibleArticles_'):
            self.assertLess(sync.index('.swap(' + vector + ')'), sync.index('LATER_READING.sync('))

    def test_memory_cleanup_contracts(self):
        open_article = method('openArticle')
        for vector in ('rows_', 'subtitles_', 'visibleArticles_'):
            self.assertIn('.swap(' + vector + ')', open_article)
        sync = method('runSync')
        self.assertIn('CatalogValidation', sync)
        self.assertGreaterEqual(sync.count('shutdownWifi()'), 2)
        back = method('handleButtons')
        self.assertIn('if (ringPos() != 0) {\n      moveRingTo(0);\n      return true;\n    }', back)


if __name__ == '__main__':
    unittest.main()
