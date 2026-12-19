#!/usr/bin/env python3
"""Host exercise of font transfer input and checks of the surrounding cleanup paths."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
test = root / 'test/mapped_input'
source = (root / 'src/activities/settings/FontDownloadActivity.cpp').read_text()
fixture = (test / 'X3HomeIntegration.cpp').read_text()
assert (test / 'MappedInputManager.cpp').read_bytes() == (root / 'src/MappedInputManager.cpp').read_bytes()

def method(text, signature):
    start = text.index(signature)
    opening = text.index('{', start)
    depth, pos = 1, opening + 1
    while depth:
        depth += (text[pos] == '{') - (text[pos] == '}')
        pos += 1
    return text[start:pos]

family = method(source, 'void FontDownloadActivity::downloadFamily(')
preview = method(source, 'void FontDownloadActivity::loadPreview()')
auto = method(source, 'void FontDownloadActivity::onWifiSelectionComplete(')
activate = method(source, 'void FontDownloadActivity::activateSelected()')
for transfer in (family, preview):
    assert transfer.index('beginX3TransferInput()') < transfer.index('HttpDownloader::downloadToFile(')
    assert transfer.index('[this]() { return pollTransferInput(); }') < transfer.index('endX3TransferInput()')
assert family.index('endX3TransferInput()') < family.index('if (!cleanupFailedFile(true)) return;\n      if (goHomeRequested_)')
assert 'cancelRequested_ && !x3TransferShortTap_' in preview
assert preview.index('endX3TransferInput()') < preview.index('Storage.remove(previewPath_)') < preview.index('onGoHome()')
assert auto.index('restoreFontsAfterAutoFailure();\n        onGoHome();') > auto.index('downloadFamily(family)')
assert activate.index('downloadFamily(family)') < activate.index('if (goHomeRequested_ &&') < activate.index('onGoHome()')
for caller in (auto, activate):
    home = caller[caller.index('if (goHomeRequested_'): ]
    assert home.index('RenderLock lock(*this);') < home.index('state_ = LOADING_MANIFEST;') < home.index('clearManifest();') < home.index('onGoHome();')
assert auto.index('if (cancelRequested_)') < auto.index('if (state_ == COMPLETE)')
short_cancel = auto[auto.index('if (cancelRequested_)'):auto.index('if (state_ == COMPLETE)')]
assert short_cancel.index('restoreFontsAfterAutoFailure();') < short_cancel.index('finish();')
assert 'state_ = autoFamilyName_.empty() ? FAMILY_LIST : LOADING_MANIFEST;' in family
bulk = method(source, 'void FontDownloadActivity::downloadAll()')
for caller in (bulk, activate):
    assert 'const bool wasSuspended = fontsSuspended_;' in caller
    assert 'if (!wasSuspended) restoreSuspendedFonts();' in caller or '&& !wasSuspended) restoreSuspendedFonts();' in caller
restore = method(source, 'void FontDownloadActivity::restoreSuspendedFonts()')
assert restore.index('if (!fontsSuspended_) return;') < restore.index('RenderLock lock(*this);') < restore.index('sdFontSystem.ensureLoaded(renderer);') < restore.index('sdFontSystem.applyUiFont(')
exit_method = method(source, 'void FontDownloadActivity::onExit()')
assert 'WiFi.getMode() == WIFI_MODE_NULL' in exit_method
assert exit_method.index('sdFontSystem.ensureLoaded(renderer);') < exit_method.index('silentRestart();')

fixture = fixture.replace('struct CatalogActivity {', '''struct FontDownloadActivity {
  MappedInputManager& mappedInput;
  bool cancelRequested_ = false, goHomeRequested_ = false, x3TransferShortTap_ = false;
  bool pollTransferInput();
};
struct CatalogActivity {''')
fixture = fixture.replace('int main() {', '''void font_transfer() {
  for (bool remapped : {false, true}) {
    for (bool longPress : {false, true}) {
      Fixture f;
      if (remapped) { settings.frontButtonBack = HalGPIO::BTN_CONFIRM; settings.frontButtonConfirm = HalGPIO::BTN_BACK; }
      FontDownloadActivity font{f.input};
      f.input.beginX3TransferInput();
      fakeMillis = 100; gpio.down[HalGPIO::BTN_BACK] = true;
      assert(!font.pollTransferInput());
      // No progress callback: the downloader polls the abort callback itself.
      fakeMillis = longPress ? 900 : 200; gpio.down[HalGPIO::BTN_BACK] = longPress;
      assert(font.pollTransferInput()); assert(font.goHomeRequested_ == longPress);
      f.input.endX3TransferInput();
      fakeMillis = 901; gpio.down[HalGPIO::BTN_BACK] = false; f.input.update();
      assert(!f.input.wasReleased(B::Back) && !f.input.consumeX3HomeLongPress());
      assert(!f.input.x3HomeReplayToken());
    }
  }
  Fixture f; gpio.x3 = false; FontDownloadActivity font{f.input};
  f.input.beginX3TransferInput(); fakeMillis = 100; gpio.down[HalGPIO::BTN_BACK] = true;
  assert(font.pollTransferInput() && !font.goHomeRequested_);
  f.input.endX3TransferInput();
}
int main() {
  font_transfer();''')
manager = (root / 'src/activities/ActivityManager.cpp').read_text()
catalog = (root / 'src/activities/CatalogActivity.cpp').read_text()
methods = [method(manager, s) for s in ['void ActivityManager::loop()', 'bool ActivityManager::allowsX3HomeGesture() const',
           'void ActivityManager::replaceActivity(', 'void ActivityManager::pushActivity(', 'void ActivityManager::popActivity()']]
methods += [method(catalog, 'bool CatalogActivity::pollDownloadInput()'),
            method(source, 'bool FontDownloadActivity::pollTransferInput()')]
with tempfile.TemporaryDirectory(prefix='font-transfer-') as directory:
    directory = Path(directory)
    (directory / 'methods.inc').write_text('\n\n'.join(methods))
    (directory / 'test.cpp').write_text(fixture)
    subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-DSIMULATOR',
                    '-DFREEINK_CAP_TOUCH=0', '-DCROSSPOINT_VECTOR_FONTS=0',
                    '-I', str(directory), '-I', str(test / 'stubs'), '-I', str(root / 'src'),
                    str(test / 'MappedInputManager.cpp'), str(directory / 'test.cpp'),
                    '-o', str(directory / 'test')], check=True)
    subprocess.run([str(directory / 'test')], check=True)
print('Font transfer cleanup ordering checks: PASS')
