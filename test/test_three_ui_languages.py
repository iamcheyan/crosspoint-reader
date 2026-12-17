"""Only the three supported UI languages remain; legacy indices migrate safely."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
translations = root / 'lib/I18n/translations'
assert {p.name for p in translations.glob('*.yaml')} == {
    'english.yaml', 'chinese-simplified.yaml', 'japanese.yaml'
}
with tempfile.TemporaryDirectory(prefix='three-ui-languages-') as directory:
    subprocess.run([sys.executable, str(root/'scripts/gen_i18n.py'), str(translations), directory],
                   check=True, stdout=subprocess.DEVNULL)
    keys = (Path(directory)/'I18nKeys.h').read_text()
    assert 'Language::ES' not in keys
    assert 'Language::JA' in keys and 'Language::ZH' in keys
    assert 'constexpr uint8_t V1_LANGUAGE_COUNT = 22;' in keys
print('PASS: exactly English, Japanese and Chinese; old indices retain migration slots')
