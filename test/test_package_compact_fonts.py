"""Offline packaging tests using tiny synthetic but structurally valid v4 fonts."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / 'scripts/package-compact-fonts.py'
sys.path.insert(0, str(ROOT / 'scripts'))
import font_preview


def fixture(language, regular_only=False):
    chars = sorted(set(font_preview.SAMPLES[language]) - {'\n'})
    intervals = b''.join(struct.pack('<III', ord(c), ord(c), i) for i, c in enumerate(chars))
    glyphs = b''.join(struct.pack('<BBHhhH2xI', 1, 1, 16, 0, 1, 1, i) for i in range(len(chars)))
    section = intervals + glyphs + bytes([0xc0]) * len(chars)
    def toc(style, offset):
        return struct.pack('<B3xIIBhhHHBBBII', style, len(chars), len(chars), 4, 2, 0,
                           0, 0, 0, 0, 0, offset, 0)
    if regular_only:
        return struct.pack('<8sHHB19x', b'CPFONT\0\0', 4, 1, 1) + toc(0, 64) + section
    return (struct.pack('<8sHHB19x', b'CPFONT\0\0', 4, 1, 2) + toc(0, 96) +
            toc(1, 96 + len(section)) + section * 2)


class PackageTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.source = self.root / 'build'
        self.source.mkdir()
        self.out = self.root / 'release'
        d = self.source / 'NotoSansSC'
        d.mkdir()
        for size in [8, 10, 12, 14, 16, 18]:
            (d / f'NotoSansSC_{size}.cpfont').write_bytes(fixture('chinese'))

    def run_pack(self, *extra, ok=True):
        result = subprocess.run([sys.executable, str(SCRIPT), '--input', str(self.source),
                                 '--output', str(self.out), '--base-url',
                                 'https://example.org/releases/v1/', '--only', 'NotoSansSC',
                                 *extra], capture_output=True, text=True)
        self.assertEqual(result.returncode == 0, ok, result.stderr)
        return result

    def test_real_preview_manifest_checksums_and_license(self):
        self.run_pack()
        manifest = json.loads((self.out / 'fonts.json').read_text())
        family = manifest['families'][0]
        self.assertEqual(len(family['files']), 7)
        self.assertEqual(family['styles'], ['regular', 'bold'])
        self.assertEqual((self.out / family['preview']['name']).read_bytes()[:2], b'BM')
        for item in family['files'] + [family['preview']]:
            data = (self.out / item['name']).read_bytes()
            self.assertEqual((item['size'], item['crc32'], item['sha256']),
                             (len(data), zlib.crc32(data), hashlib.sha256(data).hexdigest()))
        self.assertEqual((self.out / 'NotoSansSC-LICENSE.txt').read_bytes(),
                         (ROOT / 'licenses/fonts.txt').read_bytes())
        sums = (self.out / 'SHA256SUMS').read_text().splitlines()
        self.assertEqual(len(sums), len(list(self.out.iterdir())) - 1)
        for line in sums:
            digest, name = line.split('  ')
            self.assertEqual(hashlib.sha256((self.out / name).read_bytes()).hexdigest(), digest)
        self.run_pack(ok=False)

    def test_missing_extra_duplicate_and_wrong_font(self):
        font = self.source / 'NotoSansSC/NotoSansSC_8.cpfont'
        original = font.read_bytes()
        font.unlink()
        self.run_pack(ok=False)
        font.write_bytes(original)
        duplicate = self.source / 'NotoSansSC_8.cpfont'
        duplicate.write_bytes(original)
        self.run_pack(ok=False)
        duplicate.unlink()
        font.write_bytes(b'bad')
        self.run_pack(ok=False)
        font.write_bytes(original[:12] + b'\x01' + original[13:])
        self.run_pack(ok=False)
        self.assertFalse(self.out.exists())

    def test_symlink_bad_url_and_config(self):
        path = self.source / 'NotoSansSC/NotoSansSC_8.cpfont'
        path.unlink()
        path.symlink_to(self.source / 'NotoSansSC/NotoSansSC_10.cpfont')
        self.run_pack(ok=False)
        path.unlink()
        path.write_bytes(fixture('chinese'))
        self.run_pack('--base-url', 'http://example.org/a/', ok=False)
        self.run_pack('--base-url', 'https://example.org/../x/', ok=False)
        config = self.root / 'bad.yaml'
        original = (ROOT / 'scripts/sd-fonts-compact.yaml').read_text()
        for bad in [original.replace('name: NotoSansSC', 'name: ../escape'),
                    original.replace('  - 18\n', '  - 16\n', 1),
                    original + '\nfamilies: []\n']:
            config.write_text(bad)
            self.run_pack('--config', str(config), ok=False)

    def test_all_families(self):
        for name, language in [('NotoSerifSC', 'chinese'), ('WenKaiSC', 'chinese'),
                               ('NotoSansJP', 'japanese'), ('NotoSerifJP', 'japanese'),
                               ('DMSerifDisplay', 'latin')]:
            directory = self.source / name
            directory.mkdir()
            for size in [8, 10, 12, 14, 16, 18]:
                (directory / f'{name}_{size}.cpfont').write_bytes(fixture(language, name == 'DMSerifDisplay'))
        result = subprocess.run([sys.executable, str(SCRIPT), '--input', str(self.source),
                                 '--output', str(self.out), '--base-url',
                                 'https://example.org/releases/v1/'], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        manifest = json.loads((self.out / 'fonts.json').read_text())
        families = manifest['families']
        self.assertEqual(len(families), 6)
        self.assertTrue(all(len(f['files']) == 7 for f in families))
        self.assertIn({'tag': 'latin', 'label': 'English'}, manifest['scriptGroups'])
        dm = next(f for f in families if f['name'] == 'DMSerifDisplay')
        self.assertEqual(dm['styles'], ['regular'])
        self.assertEqual(dm['scripts'], ['latin'])
        license_data = (self.out / 'DMSerifDisplay-LICENSE.txt').read_bytes()
        self.assertIn((ROOT / 'scripts/DMSerifDisplay-OFL.txt').read_bytes(), license_data)
        self.assertIn(b'Noto Project Authors', license_data)
        self.assertEqual((self.out / 'DMSerifDisplay.bmp').read_bytes()[:2], b'BM')
        self.assertNotEqual((self.out / 'DMSerifDisplay.bmp').read_bytes()[62:], bytes(6144))
        for item in dm['files'] + [dm['preview']]:
            data = (self.out / item['name']).read_bytes()
            self.assertEqual((item['size'], item['crc32'], item['sha256']),
                             (len(data), zlib.crc32(data), hashlib.sha256(data).hexdigest()))

    def test_regular_only_rejects_bold_font(self):
        import shutil
        shutil.rmtree(self.source / 'NotoSansSC')
        directory = self.source / 'DMSerifDisplay'
        directory.mkdir()
        for size in [8, 10, 12, 14, 16, 18]:
            (directory / f'DMSerifDisplay_{size}.cpfont').write_bytes(fixture('latin', True))
        (directory / 'DMSerifDisplay_8.cpfont').write_bytes(fixture('latin'))
        result = subprocess.run([sys.executable, str(SCRIPT), '--input', str(self.source),
                                 '--output', str(self.out), '--base-url', 'https://example.org/releases/v1/',
                                 '--only', 'DMSerifDisplay'], capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(self.out.exists())

    def test_size_limit_rejected_before_reading_font(self):
        path = self.source / 'NotoSansSC/NotoSansSC_8.cpfont'
        with path.open('wb') as f:
            f.truncate(64 * 1024 * 1024 + 1)
        self.run_pack(ok=False)
        self.assertFalse(self.out.exists())

    def test_invalid_bold_and_missing_preview_glyph(self):
        path = self.source / 'NotoSansSC/NotoSansSC_12.cpfont'
        data = bytearray(path.read_bytes())
        struct.pack_into('<I', data, 64 + 4, 4097)
        path.write_bytes(data)
        self.run_pack(ok=False)
        path.write_bytes(fixture('japanese'))
        self.run_pack(ok=False)


if __name__ == '__main__':
    unittest.main()
