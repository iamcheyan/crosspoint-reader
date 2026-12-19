#!/usr/bin/env python3
"""Checks for conservative font-install cleanup and warning transitions."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / 'src/activities/settings/FontDownloadActivity.cpp').read_text()


def section(start, end):
    return SOURCE[SOURCE.index(start):SOURCE.index(end, SOURCE.index(start))]


class FontCleanupTest(unittest.TestCase):
    def test_cleanup_is_bounded_and_checks_failures(self):
        cleanup = section('const auto cleanupFailedFile', '    if (Storage.exists(destPath) || Storage.exists(partPath)) {')
        self.assertIn('j < createdFiles', cleanup)
        self.assertIn('Storage.exists(createdPath) && !Storage.remove(createdPath)', cleanup)
        self.assertIn('transferStarted && Storage.exists(partPath) && !Storage.remove(partPath)', cleanup)
        self.assertIn('!Storage.rmdir(familyDir)', cleanup)
        self.assertIn('fontFilesNeedCheck_ = true', cleanup)
        self.assertNotIn('deleteFamily', cleanup)
        download = section('void FontDownloadActivity::downloadFamily(', 'void FontDownloadActivity::promptDeleteSelectedFamily(')
        self.assertIn('if (!cleanupFailedFile(false)) return;', download)
        self.assertEqual(download.count('if (!cleanupFailedFile(true)) return;'), 5)
        self.assertLess(download.index('Storage.exists(destPath) || Storage.exists(partPath)'),
                        download.index('HttpDownloader::downloadToFile('))

    def test_warning_takes_precedence_over_cancel_and_home(self):
        auto = section('void FontDownloadActivity::onWifiSelectionComplete(', '// --- Manifest fetching ---')
        self.assertLess(auto.index('state_ == ERROR && fontFilesNeedCheck_'), auto.index('if (goHomeRequested_)'))
        self.assertLess(auto.index('state_ == ERROR && fontFilesNeedCheck_'), auto.index('if (cancelRequested_)'))
        self.assertIn('goHomeRequested_ && !(state_ == ERROR && fontFilesNeedCheck_)', SOURCE)
        self.assertIn('else if (fontFilesNeedCheck_)', SOURCE)

    def test_incomplete_sizes_kept_and_translated(self):
        auto = section('if (!fullReaderFontReady)', 'selectAutoFamilyForReading();\n        finish();')
        self.assertIn('STR_AUTO_FONT_INCOMPLETE_HINT', auto)
        self.assertNotIn('remove(', auto)
        for language in ('english', 'chinese-simplified', 'japanese'):
            text = (ROOT / 'lib/I18n/translations' / f'{language}.yaml').read_text()
            for key in ('STR_AUTO_FONT_CLEANUP_HINT:', 'STR_AUTO_FONT_INCOMPLETE_HINT:'):
                self.assertEqual(text.count(key), 1)
        english = (ROOT / 'lib/I18n/translations/english.yaml').read_text()
        self.assertIn('Downloaded files were kept. Back up', english)


if __name__ == '__main__':
    unittest.main()
