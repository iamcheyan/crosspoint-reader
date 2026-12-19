#!/usr/bin/env python3
"""Regression checks for the conservative automatic-font conflict path."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
activity = (ROOT / 'src/activities/settings/FontDownloadActivity.cpp').read_text()
installer = (ROOT / 'src/FontInstaller.cpp').read_text()


def method(source, signature):
    start = source.index(signature)
    opening = source.index('{', start)
    depth, pos = 1, opening + 1
    while depth:
        depth += (source[pos] == '{') - (source[pos] == '}')
        pos += 1
    return source[start:pos]


class AutoFontConflictTest(unittest.TestCase):
    def test_existing_paths_rejected_before_any_family_download(self):
        create = method(installer, 'FontInstaller::Error FontInstaller::createNewFamilyDir(')
        self.assertIn('FONTS_DIR_HIDDEN, SdCardFontRegistry::FONTS_DIR_VISIBLE', create)
        self.assertIn('{"", ".ttf", ".otf", ".ttc"}', create)
        self.assertLess(create.index('return Error::FAMILY_EXISTS'), create.index('Storage.mkdir('))
        download = method(activity, 'void FontDownloadActivity::downloadFamily(')
        failure = download[download.index('if (createResult !='):download.index('uint32_t createdFiles')]
        self.assertIn('autoFamilyConflict_ = !autoFamilyName_.empty()', failure)
        self.assertIn('return;', failure)
        self.assertNotIn('Storage.remove', failure)
        self.assertNotIn('downloadToFile', failure)

    def test_conflict_screen_gives_reversible_steps(self):
        render = method(activity, 'void FontDownloadActivity::render(')
        conflict = render[render.index('if (autoFamilyConflict_)'):render.index('} else {', render.index('if (autoFamilyConflict_)'))]
        self.assertIn('tr(STR_AUTO_FONT_CONFLICT_HINT)', conflict)
        self.assertIn('autoFamilyName_', conflict)
        self.assertIn('getScreenSafeArea(renderer, true, false)', conflict)
        self.assertIn('drawCenteredWrappedText', conflict)
        self.assertNotIn('DELETE_FIRST', conflict)
        for language in ('english', 'chinese-simplified', 'japanese'):
            translations = (ROOT / 'lib/I18n/translations' / f'{language}.yaml').read_text()
            line = next(line for line in translations.splitlines() if line.startswith('STR_AUTO_FONT_CONFLICT_HINT:'))
            for path in ('/.fonts', '/fonts', '.ttf/.otf/.ttc'):
                self.assertIn(path, line)
        english = (ROOT / 'lib/I18n/translations/english.yaml').read_text()
        hint = next(line for line in english.splitlines() if line.startswith('STR_AUTO_FONT_CONFLICT_HINT:'))
        self.assertLess(hint.index('Back up'), hint.index('check'))
        self.assertNotIn('delete', hint.lower())

    def test_success_rescans_before_reader_size_check(self):
        download = method(activity, 'void FontDownloadActivity::downloadFamily(')
        self.assertLess(download.rindex('sdFontSystem.refreshRegistry();'), download.rindex('state_ = COMPLETE;'))
        auto = method(activity, 'void FontDownloadActivity::onWifiSelectionComplete(')
        self.assertLess(auto.index('downloadFamily(family);'), auto.index('installedAfter'))
        self.assertIn('hasCompleteReaderSizes(', auto[auto.index('installedAfter'):])


if __name__ == '__main__':
    unittest.main()
