"""Exercise bounded catalog and license entry validation."""
from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'src/activities/settings/FontDownloadActivity.cpp').read_text()

def extract(signature):
    start = source.index(signature)
    opening = source.index('{', start)
    depth = 0
    for end in range(opening, len(source)):
        if source[end] == '{':
            depth += 1
        elif source[end] == '}':
            depth -= 1
            if depth == 0:
                return source[start:end + 1]
    raise AssertionError('unterminated production method: ' + signature)

def compile_run(name, body):
    with tempfile.TemporaryDirectory(prefix=name + '-') as directory:
        cpp = Path(directory) / 'test.cpp'
        binary = Path(directory) / 'test'
        cpp.write_text(body)
        subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-Wall', '-Wextra',
                        '-Werror', str(cpp), '-o', str(binary)], check=True)
        subprocess.run([str(binary)], check=True)

budget = extract('bool addCatalogBytes(')
compile_run('catalog-budget', r'''
#include <cassert>
#include <cstddef>
#include <cstdint>
''' + budget + r'''
int main() {
  size_t used = 1;
  assert(addCatalogBytes(used, 65535, 65536) && used == 65536);
  assert(!addCatalogBytes(used, 1, 65536) && used == 65536);
  used = SIZE_MAX - 2;
  assert(!addCatalogBytes(used, 8, 65536) && used == SIZE_MAX - 2);
  used = 0;
  assert(!addCatalogBytes(used, SIZE_MAX, 65536) && used == 0);
}
''')

license = extract('bool isCatalogLicense(')
compile_run('font-license-name', r'''
#include <cassert>
#include <cstring>
''' + license + r'''
int main() {
  assert(isCatalogLicense("UbuntuDerivative", "UbuntuDerivative-LICENSE.txt"));
  assert(!isCatalogLicense("Font", "Font.cpfont"));
  assert(!isCatalogLicense("Font", "Font-LICENSE.txt.evil"));
  assert(!isCatalogLicense("Font", "Other-LICENSE.txt"));
}
''')

for declaration in ('MAX_CATALOG_STRINGS = 40 * 1024', 'MAX_CATALOG_FILES = 768',
                    'MAX_CATALOG_FAMILIES = 128', 'MAX_MANIFEST_BYTES = 192 * 1024'):
    assert declaration in source
print('PASS: catalog allocations and manifest license assets have bounded validation')
