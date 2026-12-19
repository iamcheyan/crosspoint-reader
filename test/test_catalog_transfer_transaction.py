#!/usr/bin/env python3
"""Exercise catalog transaction ownership with the real mapped-input implementation."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
test = root / 'test/mapped_input'
source = (root / 'src/activities/CatalogActivity.cpp').read_text()
plugin = (root / 'src/activities/plugins/PluginCatalogActivity.cpp').read_text()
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

# A Home cancellation must bypass reparsing, including a malformed SD response.
download = method(plugin, 'void PluginCatalogActivity::downloadItem(')
assert download.index('finishDownloadHomeIfRequested(result)') < download.index('parseBrowseResponse()')

fixture = fixture.replace('  bool pollDownloadInput();', '''  bool transferInputOwned = false;
  void releaseTransferInput();
  struct TransferInputOwner {
    CatalogActivity& activity;
    bool ownsInput;
    explicit TransferInputOwner(CatalogActivity&);
    ~TransferInputOwner();
  };
  bool pollDownloadInput();''')
fixture = fixture.replace('int main() {', '''void transaction_input() {
  Fixture f; CatalogActivity catalog{f.input};
  {
    CatalogActivity::TransferInputOwner transaction(catalog);
    { CatalogActivity::TransferInputOwner file(catalog);
      fakeMillis = 100; gpio.down[HalGPIO::BTN_BACK] = true;
      assert(!catalog.pollDownloadInput()); }
    { CatalogActivity::TransferInputOwner file(catalog);
      fakeMillis = 900;
      assert(catalog.pollDownloadInput() && catalog.goHomeAfterCancel); }
  }
  fakeMillis = 901; gpio.down[HalGPIO::BTN_BACK] = false; f.input.update();
  assert(!f.input.wasReleased(B::Back) && !f.input.x3HomeReplayToken());
  // Explicit exit cleanup and subsequent scope cleanup are idempotent.
  { CatalogActivity::TransferInputOwner transaction(catalog);
    catalog.releaseTransferInput(); }
  assert(!catalog.transferInputOwned);
}
int main() {
  transaction_input();''')
manager = (root / 'src/activities/ActivityManager.cpp').read_text()
signatures = ['void ActivityManager::loop()', 'bool ActivityManager::allowsX3HomeGesture() const',
              'void ActivityManager::replaceActivity(', 'void ActivityManager::pushActivity(',
              'void ActivityManager::popActivity()']
methods = [method(manager, s) for s in signatures]
methods += [method(source, s) for s in [
    'CatalogActivity::TransferInputOwner::TransferInputOwner(',
    'CatalogActivity::TransferInputOwner::~TransferInputOwner()',
    'void CatalogActivity::releaseTransferInput()', 'bool CatalogActivity::pollDownloadInput()']]
with tempfile.TemporaryDirectory(prefix='catalog-transaction-') as directory:
    directory = Path(directory)
    (directory / 'methods.inc').write_text('\n\n'.join(methods))
    (directory / 'test.cpp').write_text(fixture)
    subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-DSIMULATOR',
                    '-DFREEINK_CAP_TOUCH=0', '-DCROSSPOINT_VECTOR_FONTS=0',
                    '-I', str(directory), '-I', str(test / 'stubs'), '-I', str(root / 'src'),
                    str(test / 'MappedInputManager.cpp'), str(directory / 'test.cpp'),
                    '-o', str(directory / 'test')], check=True)
    subprocess.run([str(directory / 'test')], check=True)
