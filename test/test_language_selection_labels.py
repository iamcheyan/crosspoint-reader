"""Language choices must remain readable without a CJK font on first boot."""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'src/activities/settings/LanguageSelectActivity.cpp').read_text()
helper = re.search(r'static const char\* languageSelectionLabel\(const Language language\) \{.*?\n\}',
                   source, re.S).group()
assert 'item.label = languageSelectionLabel(static_cast<Language>(SORTED_LANGUAGE_INDICES[i]));' in source

# Compile the actual selector, rather than duplicating its language mapping.
program = '''#include <cassert>
#include <cstring>
enum class Language { EN, JA, ZH };
''' + helper + '''
int main() {
  assert(std::strcmp(languageSelectionLabel(Language::EN), "English") == 0);
  assert(std::strcmp(languageSelectionLabel(Language::JA), "Japanese (Nihongo)") == 0);
  assert(std::strcmp(languageSelectionLabel(Language::ZH), "Chinese (Jianti Zhongwen)") == 0);
  for (auto lang : {Language::EN, Language::JA, Language::ZH}) {
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(languageSelectionLabel(lang)); *p; ++p)
      assert(*p >= 0x20 && *p <= 0x7e);
  }
}
'''
program = '#include <initializer_list>\n' + program
with tempfile.TemporaryDirectory(prefix='language-labels-') as directory:
    path = Path(directory)
    (path / 'test.cpp').write_text(program)
    subprocess.run(['c++', '-std=c++11', '-Wall', '-Wextra', '-Werror', str(path / 'test.cpp'),
                    '-o', str(path / 'test')], check=True)
    subprocess.run([str(path / 'test')], check=True)
print('PASS: language selector uses distinct ASCII labels before CJK fonts are available')
